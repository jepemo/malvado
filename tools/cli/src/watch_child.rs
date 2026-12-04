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
        .map_err(|error| format!("Cannot install Ctrl+C handler: {error}"))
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
                let _ = child.kill();
                let _ = child.wait();
                return Err(error);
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
                .ok_or_else(|| io::Error::other("watch startup gate has no pipe"))?
                .write_all(b"1");
            if let Err(error) = result {
                managed.stop();
                return Err(error);
            }
        }
        Ok(managed)
    }

    pub(crate) fn wait_bounded(&mut self) -> io::Result<Option<ExitStatus>> {
        loop {
            if interrupted() {
                self.stop();
                return Ok(None);
            }
            if let Some(status) = self.try_wait()? {
                return Ok(Some(status));
            }
            thread::sleep(WAIT_SLICE);
        }
    }

    pub(crate) fn try_wait(&mut self) -> io::Result<Option<ExitStatus>> {
        if self.stop_result.is_some() {
            return self.child.try_wait();
        }
        if platform::exited_without_reap(&mut self.child)? {
            if !self.stop() {
                return Err(io::Error::other("could not clean up the watched process"));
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
        {
            platform::terminate(&mut self.child);
            let _ = wait_until(TERM_GRACE, || {
                platform::exited_without_reap(&mut self.child)
            });
            // Signal the group before reaping its leader, while its ID still belongs to us.
            platform::kill(&mut self.child);
        }
        #[cfg(windows)]
        let job_stopped = self.job.is_some_and(|job| {
            platform::job_is_empty(job).unwrap_or(false)
                || (platform::terminate_job(job).is_ok()
                    && wait_until(KILL_TIMEOUT, || platform::job_is_empty(job)).unwrap_or(false))
        });
        #[cfg(windows)]
        if !job_stopped {
            // Closing the handle also requests termination, but we cannot confirm cleanup.
            self.close_job();
        }
        let stopped = wait_until(KILL_TIMEOUT, || self.child.try_wait().map(|s| s.is_some()))
            .unwrap_or(false);
        #[cfg(windows)]
        let stopped = stopped && job_stopped;
        self.stop_result = Some(stopped);
        stopped
    }

    #[cfg(windows)]
    fn close_job(&mut self) {
        if let Some(job) = self.job.take() {
            unsafe {
                windows_sys::Win32::Foundation::CloseHandle(job);
            }
        }
    }
}

impl Drop for ManagedChild {
    fn drop(&mut self) {
        if self.stop_result.is_none() {
            let _ = self.stop();
        }
        #[cfg(windows)]
        self.close_job();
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
            .map_err(|_| io::Error::other("child PID is out of range"))?;
        unsafe {
            let mut info: libc::siginfo_t = std::mem::zeroed();
            let result = libc::waitid(
                libc::P_PID,
                pid as _,
                &mut info,
                libc::WEXITED | libc::WNOHANG | libc::WNOWAIT,
            );
            if result == -1 {
                return Err(io::Error::last_os_error());
            }
            Ok(info.si_pid() != 0)
        }
    }

    pub(super) fn terminate(child: &mut Child) {
        signal_group(child, libc::SIGTERM);
    }

    pub(super) fn kill(child: &mut Child) {
        signal_group(child, libc::SIGKILL);
    }

    fn signal_group(child: &Child, signal: libc::c_int) {
        let Ok(pid) = libc::pid_t::try_from(child.id()) else {
            return;
        };
        unsafe {
            libc::kill(-pid, signal);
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
