// SPDX-License-Identifier: Apache-2.0

use std::io::{self, Write};
use std::process::{Child, Command, ExitStatus};
use std::sync::atomic::{AtomicBool, Ordering};
use std::thread;
use std::time::{Duration, Instant};

static INTERRUPTED: AtomicBool = AtomicBool::new(false);
const WAIT_SLICE: Duration = Duration::from_millis(40);
#[cfg(unix)]
const TERM_GRACE: Duration = Duration::from_millis(500);
const KILL_TIMEOUT: Duration = Duration::from_secs(2);

fn wait_until(timeout: Duration, mut ready: impl FnMut() -> io::Result<bool>) -> io::Result<bool> {
    let deadline = Instant::now() + timeout;
    loop {
        if ready()? {
            return Ok(true);
        }
        if Instant::now() >= deadline {
            return Ok(false);
        }
        thread::sleep(WAIT_SLICE);
    }
}

pub(crate) fn install_interrupt_handler() -> Result<(), String> {
    ctrlc::set_handler(|| INTERRUPTED.store(true, Ordering::SeqCst))
        .map_err(|error| format!("[watch] Cannot install Ctrl+C handler: {error}"))
}

pub(crate) fn interrupted() -> bool {
    INTERRUPTED.load(Ordering::SeqCst)
}

pub(crate) struct ManagedChild {
    child: Child,
    stop_result: Option<bool>,
    #[cfg(windows)]
    job: Option<windows_sys::Win32::Foundation::HANDLE>,
}

impl ManagedChild {
    pub(crate) fn spawn(command: &mut Command, gated: bool) -> io::Result<Self> {
        if gated {
            command.stdin(std::process::Stdio::piped());
        }
        platform::configure(command);
        let child = command.spawn()?;
        #[cfg(windows)]
        let job = match platform::assign_job(&child) {
            Ok(job) => job,
            Err(error) => {
                let mut child = child;
                let kill_error = child.kill().err();
                return match child.wait() {
                    Ok(_) => Err(error),
                    Err(wait_error) => Err(io::Error::other(format!(
                        "Could not confirm cleanup after job assignment failed ({error}); wait failed: {wait_error}; kill result: {}",
                        kill_error.map_or_else(|| "success".to_owned(), |error| error.to_string())
                    ))),
                };
            }
        };
        let mut managed = Self {
            child,
            stop_result: None,
            #[cfg(windows)]
            job: Some(job),
        };
        if gated {
            let result = managed
                .child
                .stdin
                .take()
                .ok_or_else(|| io::Error::other("Startup gate has no pipe"))?
                .write_all(b"1");
            if let Err(error) = result {
                if managed.stop() {
                    return Err(error);
                }
                return Err(io::Error::other(format!(
                    "Startup gate failed ({error}) and child cleanup could not be confirmed"
                )));
            }
        }
        Ok(managed)
    }

    pub(crate) fn wait_checker_bounded(
        &mut self,
        timeout: Duration,
    ) -> io::Result<Option<ExitStatus>> {
        let start = Instant::now();
        let deadline = start + timeout;
        loop {
            // The syntax checker only parses source; it never runs game Lua or
            // creates game processes. Reap an exited checker directly instead
            // of signaling its process group while its leader is a zombie.
            if let Some(status) = self.child.try_wait().map_err(|error| {
                io::Error::other(format!("[watch] Cannot wait for syntax checker: {error}"))
            })? {
                #[cfg(unix)]
                {
                    self.stop_result = Some(true);
                }
                #[cfg(windows)]
                if !self.stop() {
                    return Err(io::Error::other(
                        "[watch] Could not confirm cleanup of exited syntax checker",
                    ));
                }
                return Ok(Some(status));
            }
            if interrupted() {
                self.stop_checker()?;
                return Ok(None);
            }
            if Instant::now() >= deadline {
                self.stop_checker()?;
                return Ok(None);
            }
            // Most syntax checks finish in a few milliseconds. Avoid paying a
            // full wait interval for every source file in a normal project.
            let interval = if start.elapsed() < Duration::from_millis(20) {
                Duration::from_millis(2)
            } else {
                WAIT_SLICE
            };
            thread::sleep(interval.min(deadline.saturating_duration_since(Instant::now())));
        }
    }

    fn stop_checker(&mut self) -> io::Result<()> {
        #[cfg(unix)]
        {
            if self
                .child
                .try_wait()
                .map_err(|error| {
                    io::Error::other(format!("[watch] Cannot wait for syntax checker: {error}"))
                })?
                .is_some()
            {
                self.stop_result = Some(true);
                return Ok(());
            }
            if let Err(kill_error) = self.child.kill() {
                if self
                    .child
                    .try_wait()
                    .map_err(|error| {
                        io::Error::other(format!("[watch] Cannot wait for syntax checker: {error}"))
                    })?
                    .is_some()
                {
                    self.stop_result = Some(true);
                    return Ok(());
                }
                return Err(io::Error::other(format!(
                    "[watch] Cannot kill syntax checker: {kill_error}"
                )));
            }
            let reaped = wait_until(KILL_TIMEOUT, || {
                self.child.try_wait().map(|status| status.is_some())
            })
            .map_err(|error| {
                io::Error::other(format!("[watch] Cannot wait for syntax checker: {error}"))
            })?;
            self.stop_result = Some(reaped);
            if !reaped {
                return Err(io::Error::other(
                    "[watch] Could not confirm syntax checker cleanup",
                ));
            }
        }
        #[cfg(windows)]
        if !self.stop() {
            return Err(io::Error::other(
                "[watch] Could not confirm syntax checker cleanup",
            ));
        }
        Ok(())
    }

    pub(crate) fn try_wait(&mut self) -> io::Result<Option<ExitStatus>> {
        if self.stop_result.is_some() {
            return self.child.try_wait();
        }
        if platform::exited_without_reap(&mut self.child)? {
            if !self.stop() {
                return Err(io::Error::other(
                    "[watch] Could not clean up the watched process",
                ));
            }
            return self.child.try_wait();
        }
        Ok(None)
    }

    pub(crate) fn stop(&mut self) -> bool {
        if let Some(result) = self.stop_result {
            return result;
        }
        #[cfg(unix)]
        let signal_ok = {
            let mut signal_ok = true;
            let exited_before_term = match platform::exited_without_reap(&mut self.child) {
                Ok(exited) => exited,
                Err(error) => {
                    signal_ok = false;
                    eprintln!("[watch] Cannot check child before SIGTERM: {error}");
                    false
                }
            };
            if let Err(error) = platform::terminate(&mut self.child) {
                let exited_after_term_error = match platform::exited_without_reap(&mut self.child) {
                    Ok(exited) => exited,
                    Err(check_error) => {
                        signal_ok = false;
                        eprintln!("[watch] Cannot check child after SIGTERM error: {check_error}");
                        false
                    }
                };
                if !platform::darwin_exited_group_signal_error(
                    &error,
                    exited_before_term || exited_after_term_error,
                ) {
                    signal_ok = false;
                    eprintln!("[watch] SIGTERM failed: {error}");
                }
            }
            let exited_after_term = match wait_until(TERM_GRACE, || {
                platform::exited_without_reap(&mut self.child)
            }) {
                Ok(exited) => exited,
                Err(error) => {
                    signal_ok = false;
                    eprintln!("[watch] Cannot check child after SIGTERM: {error}");
                    false
                }
            };
            // Signal the group before reaping its leader, while its ID still belongs to us.
            if let Err(error) = platform::kill(&mut self.child) {
                let exited_after_kill_error = match platform::exited_without_reap(&mut self.child) {
                    Ok(exited) => exited,
                    Err(check_error) => {
                        signal_ok = false;
                        eprintln!("[watch] Cannot check child after SIGKILL error: {check_error}");
                        false
                    }
                };
                if !platform::darwin_exited_group_signal_error(
                    &error,
                    exited_before_term || exited_after_term || exited_after_kill_error,
                ) {
                    signal_ok = false;
                    eprintln!("[watch] SIGKILL failed: {error}");
                }
            }
            signal_ok
        };
        #[cfg(windows)]
        let job_stopped = self
            .job
            .is_some_and(|job| match platform::job_is_empty(job) {
                Ok(true) => true,
                Ok(false) => match platform::terminate_job(job) {
                    Ok(()) => match wait_until(KILL_TIMEOUT, || platform::job_is_empty(job)) {
                        Ok(stopped) => stopped,
                        Err(error) => {
                            eprintln!("[watch] Cannot confirm Windows job cleanup: {error}");
                            false
                        }
                    },
                    Err(error) => {
                        eprintln!("[watch] Cannot terminate Windows job: {error}");
                        false
                    }
                },
                Err(error) => {
                    eprintln!("[watch] Cannot check Windows job: {error}");
                    false
                }
            });
        #[cfg(windows)]
        if !job_stopped {
            // Closing the handle also requests termination, but we cannot confirm cleanup.
            self.close_job();
        }
        let stopped = match wait_until(KILL_TIMEOUT, || self.child.try_wait().map(|s| s.is_some()))
        {
            Ok(stopped) => stopped,
            Err(error) => {
                eprintln!("[watch] Cannot confirm child cleanup: {error}");
                false
            }
        };
        #[cfg(windows)]
        let stopped = stopped && job_stopped;
        #[cfg(unix)]
        let stopped = stopped && signal_ok;
        self.stop_result = Some(stopped);
        stopped
    }

    #[cfg(windows)]
    fn close_job(&mut self) {
        if let Some(job) = self.job.take() {
            unsafe {
                if windows_sys::Win32::Foundation::CloseHandle(job) == 0 {
                    eprintln!(
                        "[watch] Cannot close Windows job handle: {}",
                        io::Error::last_os_error()
                    );
                }
            }
        }
    }
}

impl Drop for ManagedChild {
    fn drop(&mut self) {
        if self.stop_result.is_none() && !self.stop() {
            eprintln!("[watch] Could not confirm child cleanup during drop");
        }
        #[cfg(windows)]
        self.close_job();
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::sync::Mutex;

    static INTERRUPT_TEST_LOCK: Mutex<()> = Mutex::new(());

    #[cfg(unix)]
    #[test]
    fn checker_timeout_kills_and_reaps_child() {
        let _lock = INTERRUPT_TEST_LOCK.lock().unwrap();
        INTERRUPTED.store(false, Ordering::SeqCst);
        let mut command = Command::new("sh");
        command.args(["-c", "trap '' TERM; exec sleep 30"]);
        let mut child = ManagedChild::spawn(&mut command, false).unwrap();
        assert!(
            child
                .wait_checker_bounded(Duration::from_millis(300))
                .unwrap()
                .is_none()
        );
        assert_eq!(child.stop_result, Some(true));
        assert!(child.child.try_wait().unwrap().is_some());
    }

    #[cfg(unix)]
    #[test]
    fn interrupted_checker_kills_and_reaps_child() {
        let _lock = INTERRUPT_TEST_LOCK.lock().unwrap();
        INTERRUPTED.store(false, Ordering::SeqCst);
        let mut command = Command::new("sh");
        command.args(["-c", "trap '' TERM; exec sleep 30"]);
        let mut child = ManagedChild::spawn(&mut command, false).unwrap();
        thread::sleep(Duration::from_millis(150));
        INTERRUPTED.store(true, Ordering::SeqCst);
        assert!(
            child
                .wait_checker_bounded(Duration::from_secs(2))
                .unwrap()
                .is_none()
        );
        INTERRUPTED.store(false, Ordering::SeqCst);
        assert_eq!(child.stop_result, Some(true));
        assert!(child.child.try_wait().unwrap().is_some());
    }

    #[cfg(unix)]
    #[test]
    fn exited_checker_is_reaped_without_group_signals() {
        let mut command = Command::new("true");
        let mut child = ManagedChild::spawn(&mut command, false).unwrap();
        let status = child
            .wait_checker_bounded(Duration::from_secs(2))
            .unwrap()
            .unwrap();
        assert!(status.success());
        assert_eq!(child.stop_result, Some(true));
    }

    #[cfg(unix)]
    #[test]
    fn exited_game_leader_is_cleaned_up_before_reaping() {
        let mut command = Command::new("true");
        let mut child = ManagedChild::spawn(&mut command, false).unwrap();
        assert!(
            wait_until(Duration::from_secs(2), || {
                platform::exited_without_reap(&mut child.child)
            })
            .unwrap()
        );
        assert!(child.stop());
        assert!(child.child.try_wait().unwrap().is_some());
    }
}

#[cfg(unix)]
mod platform {
    use super::*;
    use std::os::unix::process::CommandExt;

    pub(super) fn configure(command: &mut Command) {
        unsafe {
            command.pre_exec(|| {
                if libc::setpgid(0, 0) == -1 {
                    return Err(io::Error::last_os_error());
                }
                Ok(())
            });
        }
    }

    pub(super) fn exited_without_reap(child: &mut Child) -> io::Result<bool> {
        let pid = libc::pid_t::try_from(child.id())
            .map_err(|_| io::Error::other("Child PID is out of range"))?;
        unsafe {
            let mut info: libc::siginfo_t = std::mem::zeroed();
            let result = libc::waitid(
                libc::P_PID,
                pid as _,
                &mut info,
                libc::WEXITED | libc::WNOHANG | libc::WNOWAIT,
            );
            if result == -1 {
                return Err(io::Error::other(format!(
                    "[watch] Could not check child with waitid: {}",
                    io::Error::last_os_error()
                )));
            }
            Ok(info.si_pid() != 0)
        }
    }

    pub(super) fn terminate(child: &mut Child) -> io::Result<()> {
        signal_group(child, libc::SIGTERM)
    }

    pub(super) fn kill(child: &mut Child) -> io::Result<()> {
        signal_group(child, libc::SIGKILL)
    }

    pub(super) fn darwin_exited_group_signal_error(error: &io::Error, leader_exited: bool) -> bool {
        #[cfg(target_os = "macos")]
        {
            leader_exited && error.raw_os_error() == Some(libc::EPERM)
        }
        #[cfg(not(target_os = "macos"))]
        {
            let _ = (error, leader_exited);
            false
        }
    }

    fn signal_group(child: &Child, signal: libc::c_int) -> io::Result<()> {
        let pid = libc::pid_t::try_from(child.id())
            .map_err(|_| io::Error::other("Child PID is out of range"))?;
        unsafe {
            if libc::kill(-pid, signal) == 0 {
                return Ok(());
            }
            let error = io::Error::last_os_error();
            if error.raw_os_error() == Some(libc::ESRCH) {
                return Ok(());
            }
            Err(error)
        }
    }
}

#[cfg(windows)]
mod platform {
    use super::*;
    use std::os::windows::io::AsRawHandle;
    use std::os::windows::process::CommandExt;
    use windows_sys::Win32::System::JobObjects::{
        AssignProcessToJobObject, CreateJobObjectW, JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE,
        JOBOBJECT_BASIC_ACCOUNTING_INFORMATION, JOBOBJECT_EXTENDED_LIMIT_INFORMATION,
        JobObjectBasicAccountingInformation, JobObjectExtendedLimitInformation,
        QueryInformationJobObject, SetInformationJobObject, TerminateJobObject,
    };
    use windows_sys::Win32::System::Threading::CREATE_NEW_PROCESS_GROUP;

    pub(super) fn configure(command: &mut Command) {
        command.creation_flags(CREATE_NEW_PROCESS_GROUP);
    }

    pub(super) fn exited_without_reap(child: &mut Child) -> io::Result<bool> {
        child.try_wait().map(|status| status.is_some())
    }

    pub(super) fn assign_job(child: &Child) -> io::Result<windows_sys::Win32::Foundation::HANDLE> {
        unsafe {
            let job = CreateJobObjectW(std::ptr::null(), std::ptr::null());
            if job.is_null() {
                return Err(io::Error::last_os_error());
            }
            let mut limits: JOBOBJECT_EXTENDED_LIMIT_INFORMATION = std::mem::zeroed();
            limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            if SetInformationJobObject(
                job,
                JobObjectExtendedLimitInformation,
                &limits as *const _ as *const _,
                std::mem::size_of_val(&limits) as u32,
            ) == 0
                || AssignProcessToJobObject(job, child.as_raw_handle() as _) == 0
            {
                let error = io::Error::last_os_error();
                windows_sys::Win32::Foundation::CloseHandle(job);
                return Err(error);
            }
            Ok(job)
        }
    }

    pub(super) fn terminate_job(job: windows_sys::Win32::Foundation::HANDLE) -> io::Result<()> {
        if unsafe { TerminateJobObject(job, 1) } == 0 {
            return Err(io::Error::last_os_error());
        }
        Ok(())
    }

    pub(super) fn job_is_empty(job: windows_sys::Win32::Foundation::HANDLE) -> io::Result<bool> {
        unsafe {
            let mut info: JOBOBJECT_BASIC_ACCOUNTING_INFORMATION = std::mem::zeroed();
            if QueryInformationJobObject(
                job,
                JobObjectBasicAccountingInformation,
                &mut info as *mut _ as *mut _,
                std::mem::size_of_val(&info) as u32,
                std::ptr::null_mut(),
            ) == 0
            {
                return Err(io::Error::last_os_error());
            }
            Ok(info.ActiveProcesses == 0)
        }
    }
}
