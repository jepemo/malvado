// SPDX-License-Identifier: Apache-2.0

#[cfg(unix)]
use std::io::Read;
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
const RETIRE_TIMEOUT: Duration = Duration::from_secs(2);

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
    host: Option<HostControl>,
    generation_exit: Option<i32>,
    #[cfg(windows)]
    job: Option<windows_sys::Win32::Foundation::HANDLE>,
}

struct HostControl {
    channel: platform::Channel,
    sheltered: bool,
}

impl ManagedChild {
    pub(crate) fn spawn(command: &mut Command, gated: bool) -> io::Result<Self> {
        Self::spawn_internal(command, gated, false)
    }

    pub(crate) fn spawn_retained(command: &mut Command) -> io::Result<Self> {
        Self::spawn_internal(command, false, true)
    }

    fn spawn_internal(command: &mut Command, gated: bool, retained: bool) -> io::Result<Self> {
        let prepared = if retained {
            Some(platform::Channel::prepare(command)?)
        } else {
            None
        };
        if gated {
            command.stdin(std::process::Stdio::piped());
        } else if retained {
            command.stdin(std::process::Stdio::null());
        }
        platform::configure(command);
        let child = command.spawn()?;
        // The parent never retains either child endpoint. The host marks its
        // connected endpoint non-inheritable before executing game Lua.
        let prepared = prepared.map(|prepared| prepared.finish_spawn());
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
        let host = match prepared {
            Some(prepared) => match prepared.and_then(|channel| channel.connect()) {
                Ok(channel) => Some(HostControl {
                    channel,
                    sheltered: false,
                }),
                Err(error) => {
                    let mut managed = Self {
                        child,
                        stop_result: None,
                        host: None,
                        generation_exit: None,
                        #[cfg(windows)]
                        job: Some(job),
                    };
                    if !managed.stop() {
                        return Err(io::Error::other(format!(
                            "Watch transport failed ({error}) and child cleanup could not be confirmed"
                        )));
                    }
                    return Err(error);
                }
            },
            None => None,
        };
        let mut managed = Self {
            child,
            stop_result: None,
            host,
            generation_exit: None,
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
        } else if retained {
            // The host sends H before parsing its launch arguments. A is sent
            // only after Job/group assignment and transport establishment.
            let authorization = (|| {
                let host = managed.host.as_mut().unwrap();
                let deadline = Instant::now() + RETIRE_TIMEOUT;
                host.channel.read_expected(b'H', deadline)?;
                host.channel.write_all(b"A")
            })();
            if let Err(error) = authorization {
                if managed.stop() {
                    return Err(error);
                }
                return Err(io::Error::other(format!(
                    "Retained startup authorization failed ({error}) and child cleanup could not be confirmed"
                )));
            }
        }
        Ok(managed)
    }

    pub(crate) fn is_retained(&self) -> bool {
        self.host.is_some()
    }

    pub(crate) fn is_idle(&self) -> bool {
        self.host.as_ref().is_some_and(|host| host.sheltered)
    }

    pub(crate) fn take_generation_exit(&mut self) -> Option<i32> {
        self.generation_exit.take()
    }

    pub(crate) fn request_retire(&mut self) -> io::Result<bool> {
        let Some(host) = self.host.as_mut() else {
            return Ok(false);
        };
        if host.sheltered {
            return Ok(true);
        }
        host.channel.write_all(b"R")?;
        let deadline = Instant::now() + RETIRE_TIMEOUT;
        let response = match host.channel.read_response(deadline) {
            Ok(response) => response,
            Err(_) => return Ok(false),
        };
        if response == b'C' {
            // Natural close/completion can win the race with this edit. The
            // host never received R, but its retirement record is still valid.
            return match self.read_retirement_body(deadline) {
                Ok(_) => Ok(true),
                Err(_) => Ok(false),
            };
        }
        if response != b'R' {
            return Ok(false);
        }
        match self.read_retirement(deadline) {
            Ok(_) => Ok(true),
            Err(error) => {
                eprintln!("[watch] Retained host did not retire cleanly: {error}");
                Ok(false)
            }
        }
    }

    pub(crate) fn start_generation(&mut self, command: &Command) -> io::Result<()> {
        let host = self
            .host
            .as_mut()
            .ok_or_else(|| io::Error::other("Not a retained watch host"))?;
        if !host.sheltered {
            return Err(io::Error::other(
                "Refusing to start before generation cleanup was confirmed",
            ));
        }
        host.channel.start(command)?;
        // B is only readiness: Unix has left the shelter and arguments are
        // loaded. G separately authorizes execution. Any error after START is
        // consumed by the caller without replaying this revision.
        host.channel
            .read_expected(b'B', Instant::now() + RETIRE_TIMEOUT)?;
        host.channel.write_all(b"G")?;
        host.sheltered = false;
        Ok(())
    }

    fn read_retirement(&mut self, deadline: Instant) -> io::Result<i32> {
        self.host
            .as_mut()
            .unwrap()
            .channel
            .read_expected(b'C', deadline)?;
        self.read_retirement_body(deadline)
    }

    fn read_retirement_body(&mut self, deadline: Instant) -> io::Result<i32> {
        let result = self
            .host
            .as_mut()
            .unwrap()
            .channel
            .read_retired_body(deadline)?;
        self.cleanup_retired_generation()?;
        self.host.as_mut().unwrap().sheltered = true;
        Ok(result)
    }

    fn cleanup_retired_generation(&mut self) -> io::Result<()> {
        #[cfg(unix)]
        {
            platform::cleanup_generation(&self.child)
        }
        #[cfg(windows)]
        {
            let job = self
                .job
                .ok_or_else(|| io::Error::other("Missing watch Job"))?;
            platform::cleanup_job_except(job, self.child.id())
        }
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
        if self.host.as_ref().is_some_and(|host| !host.sheltered)
            && self.host.as_ref().unwrap().channel.retirement_available()?
        {
            match self.read_retirement(Instant::now() + RETIRE_TIMEOUT) {
                Ok(code) => {
                    eprintln!(
                        "[watch] Game generation exited {}. Waiting for changes...",
                        if code == 0 {
                            "normally"
                        } else {
                            "with an error"
                        }
                    );
                    self.generation_exit = Some(code);
                }
                Err(error) if error.kind() == io::ErrorKind::UnexpectedEof => {
                    // The host can die between the liveness check and the IPC
                    // read. Recover through the ordinary reaping path instead
                    // of terminating the watcher on a transport EOF.
                    let exited = wait_until(KILL_TIMEOUT, || {
                        platform::exited_without_reap(&mut self.child)
                    })?;
                    if !exited || !self.stop() {
                        return Err(io::Error::other(
                            "Watch host disconnected without confirming process cleanup",
                        ));
                    }
                    return self.child.try_wait();
                }
                Err(error) => return Err(error),
            }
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
            let retained = self.host.is_some();
            if retained && let Err(error) = platform::terminate_host(&self.child) {
                eprintln!("[watch] Direct SIGTERM to retained host failed: {error}");
                signal_ok = false;
            }
            // The reserved generation PGID is safe whether the host is sheltered
            // or has just entered a new generation. Never signal the shelter itself.
            if let Err(error) = platform::terminate(&self.child) {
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
            // A retained host also needs a direct signal in the shelter/START race.
            if retained && let Err(error) = platform::kill_host(&self.child) {
                eprintln!("[watch] Direct SIGKILL to retained host failed: {error}");
                signal_ok = false;
            }
            if let Err(error) = platform::kill(&self.child) {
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
            match platform::confirm_generation_empty(&self.child) {
                Ok(true) => {}
                Ok(false) => {
                    eprintln!("[watch] Live members remain in the retired process group");
                    signal_ok = false;
                }
                Err(error) => {
                    eprintln!("[watch] Cannot confirm process group cleanup: {error}");
                    signal_ok = false;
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
    fn fake_host(mode: &str) -> Command {
        let script = format!(
            r#"import os, sys, time
request, reply = map(int, sys.argv[1].split('=', 1)[1].split(','))
os.write(reply, b'H')
assert os.read(request, 1) == b'A'
assert os.read(request, 1) == b'R'
os.write(reply, b'R')
os.setpgid(0, os.getpgid(os.getppid()))
os.write(reply, b'C' + bytes([0, 1]))
mode = {mode:?}
if mode == 'stall':
    os.read(request, 1)
    time.sleep(30)
else:
    header = os.read(request, 5)
    assert header[0:1] == b'S'
    count = int.from_bytes(header[1:5], 'little')
    for _ in range(count):
        size = int.from_bytes(os.read(request, 4), 'little')
        remaining = size
        while remaining:
            remaining -= len(os.read(request, remaining))
    time.sleep(3)
    os.write(reply, b'B')
    time.sleep(30)
"#,
        );
        let mut command = Command::new("python3");
        command.args(["-c", &script]);
        command
    }

    #[cfg(unix)]
    #[test]
    fn retained_host_death_before_connect_is_bounded_and_cleaned() {
        let _lock = INTERRUPT_TEST_LOCK.lock().unwrap();
        INTERRUPTED.store(false, Ordering::SeqCst);
        let mut command = Command::new("python3");
        command.args(["-c", "import os; os._exit(1)"]);
        let started = Instant::now();
        assert!(ManagedChild::spawn_retained(&mut command).is_err());
        assert!(started.elapsed() < RETIRE_TIMEOUT + Duration::from_secs(1));
    }

    #[cfg(unix)]
    #[test]
    fn stalled_start_write_is_bounded_and_cleaned() {
        let _lock = INTERRUPT_TEST_LOCK.lock().unwrap();
        INTERRUPTED.store(false, Ordering::SeqCst);
        let mut command = fake_host("stall");
        let mut child = ManagedChild::spawn_retained(&mut command).unwrap();
        assert!(child.request_retire().unwrap());
        let mut start = Command::new("unused");
        start.arg("x".repeat(8 * 1024 * 1024));
        let started = Instant::now();
        assert!(child.start_generation(&start).is_err());
        assert!(started.elapsed() < RETIRE_TIMEOUT + Duration::from_secs(1));
        assert!(child.stop());
    }

    #[cfg(unix)]
    #[test]
    fn late_ready_is_not_authorized_or_replayed() {
        let _lock = INTERRUPT_TEST_LOCK.lock().unwrap();
        INTERRUPTED.store(false, Ordering::SeqCst);
        let mut command = fake_host("late");
        let mut child = ManagedChild::spawn_retained(&mut command).unwrap();
        assert!(child.request_retire().unwrap());
        let start = Command::new("unused");
        assert!(child.start_generation(&start).is_err());
        assert!(child.stop());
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
    #[cfg(target_os = "linux")]
    use std::fs;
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

    pub(super) fn terminate(child: &Child) -> io::Result<()> {
        signal_group(child, libc::SIGTERM)
    }

    pub(super) fn kill(child: &Child) -> io::Result<()> {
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

    fn signal_host(child: &Child, signal: libc::c_int) -> io::Result<()> {
        let pid = libc::pid_t::try_from(child.id())
            .map_err(|_| io::Error::other("Child PID is out of range"))?;
        unsafe {
            if libc::kill(pid, signal) == 0 {
                return Ok(());
            }
            let error = io::Error::last_os_error();
            if error.raw_os_error() == Some(libc::ESRCH) {
                return Ok(());
            }
            Err(error)
        }
    }

    pub(super) fn terminate_host(child: &Child) -> io::Result<()> {
        signal_host(child, libc::SIGTERM)
    }

    pub(super) fn kill_host(child: &Child) -> io::Result<()> {
        signal_host(child, libc::SIGKILL)
    }

    pub(super) fn cleanup_generation(child: &Child) -> io::Result<()> {
        terminate(child)?;
        let deadline = Instant::now() + TERM_GRACE;
        loop {
            if !group_exists(child)? {
                return Ok(());
            }
            if Instant::now() >= deadline {
                break;
            }
            thread::sleep(WAIT_SLICE);
        }
        kill(child)?;
        if confirm_generation_empty(child)? {
            Ok(())
        } else {
            Err(io::Error::other("Retired Unix process group is not empty"))
        }
    }

    pub(super) fn confirm_generation_empty(child: &Child) -> io::Result<bool> {
        let deadline = Instant::now() + KILL_TIMEOUT;
        while group_has_live_members(child)? {
            if Instant::now() >= deadline {
                return Ok(false);
            }
            thread::sleep(WAIT_SLICE);
        }
        Ok(true)
    }

    fn group_has_live_members(child: &Child) -> io::Result<bool> {
        let pgid = child.id();
        #[cfg(target_os = "linux")]
        {
            for entry in fs::read_dir("/proc")? {
                let entry = entry?;
                let name = entry.file_name();
                if !name.as_encoded_bytes().iter().all(u8::is_ascii_digit) {
                    continue;
                }
                let Ok(stat) = fs::read_to_string(entry.path().join("stat")) else {
                    continue; // The process exited during enumeration.
                };
                let Some(end) = stat.rfind(')') else { continue };
                let mut fields = stat[end + 1..].split_whitespace();
                let Some(state) = fields.next() else { continue };
                let _ppid = fields.next();
                let Some(group) = fields.next() else { continue };
                if group == pgid.to_string() && state != "Z" && state != "X" {
                    return Ok(true);
                }
            }
            Ok(false)
        }
        #[cfg(target_os = "macos")]
        {
            let output = Command::new("/bin/ps")
                .args(["-axo", "pgid=,stat="])
                .output()?;
            if !output.status.success() {
                return Err(io::Error::other("Cannot inspect Unix process group"));
            }
            let text = String::from_utf8_lossy(&output.stdout);
            for line in text.lines() {
                let mut fields = line.split_whitespace();
                let Some(group) = fields.next() else { continue };
                let Some(state) = fields.next() else { continue };
                if group == pgid.to_string() && !state.starts_with('Z') {
                    return Ok(true);
                }
            }
            Ok(false)
        }
        #[cfg(not(any(target_os = "linux", target_os = "macos")))]
        {
            group_exists(child)
        }
    }

    fn group_exists(child: &Child) -> io::Result<bool> {
        let pid = libc::pid_t::try_from(child.id())
            .map_err(|_| io::Error::other("Child PID is out of range"))?;
        unsafe {
            if libc::kill(-pid, 0) == 0 {
                return Ok(true);
            }
            let error = io::Error::last_os_error();
            match error.raw_os_error() {
                Some(libc::ESRCH) => Ok(false),
                // macOS reports EPERM for an exited group's reserved ID.
                Some(libc::EPERM) if cfg!(target_os = "macos") => Ok(false),
                _ => Err(error),
            }
        }
    }

    use std::os::fd::{AsRawFd, FromRawFd, IntoRawFd};
    use std::os::unix::net::UnixStream;

    pub(super) struct Channel {
        requests: UnixStream,
        replies: UnixStream,
    }

    pub(super) struct PreparedChannel {
        channel: Option<Channel>,
        child_request: Option<std::os::fd::OwnedFd>,
        child_reply: Option<std::os::fd::OwnedFd>,
    }

    impl Channel {
        pub(super) fn prepare(command: &mut Command) -> io::Result<PreparedChannel> {
            let (request_supervisor, request_host) = UnixStream::pair()?;
            request_supervisor.set_nonblocking(true)?;
            let (reply_supervisor, reply_host) = UnixStream::pair()?;
            let request_fd = request_host.into_raw_fd();
            let reply_fd = reply_host.into_raw_fd();
            unsafe {
                command.pre_exec(move || {
                    for fd in [request_fd, reply_fd] {
                        if libc::fcntl(fd, libc::F_SETFD, 0) == -1 {
                            return Err(io::Error::last_os_error());
                        }
                    }
                    Ok(())
                });
            }
            command.arg(format!("--watch-host={request_fd},{reply_fd}"));
            Ok(PreparedChannel {
                channel: Some(Channel {
                    requests: request_supervisor,
                    replies: reply_supervisor,
                }),
                child_request: Some(unsafe { std::os::fd::OwnedFd::from_raw_fd(request_fd) }),
                child_reply: Some(unsafe { std::os::fd::OwnedFd::from_raw_fd(reply_fd) }),
            })
        }

        pub(super) fn connect(self) -> io::Result<Self> {
            Ok(self)
        }

        pub(super) fn write_all(&mut self, bytes: &[u8]) -> io::Result<()> {
            write_deadline(&self.requests, bytes, Instant::now() + RETIRE_TIMEOUT)
        }

        pub(super) fn retirement_available(&self) -> io::Result<bool> {
            wait_fd(self.replies.as_raw_fd(), true, Duration::ZERO)
        }

        pub(super) fn read_response(&mut self, deadline: Instant) -> io::Result<u8> {
            let mut byte = [0];
            read_deadline(&self.replies, &mut byte, deadline)?;
            Ok(byte[0])
        }

        pub(super) fn read_expected(&mut self, expected: u8, deadline: Instant) -> io::Result<()> {
            if self.read_response(deadline)? == expected {
                Ok(())
            } else {
                Err(io::Error::other("Unexpected watch host response"))
            }
        }

        pub(super) fn read_retired_body(&mut self, deadline: Instant) -> io::Result<i32> {
            let mut result = [0; 2];
            read_deadline(&self.replies, &mut result, deadline)?;
            Ok(i32::from(result[0]))
        }

        pub(super) fn start(&mut self, command: &Command) -> io::Result<()> {
            let mut packet = Vec::new();
            packet.push(b'S');
            let count = u32::try_from(command.get_args().len())
                .map_err(|_| io::Error::other("Too many watch arguments"))?;
            packet.extend(count.to_le_bytes());
            for argument in command.get_args() {
                use std::os::unix::ffi::OsStrExt;
                let bytes = argument.as_bytes();
                let length = u32::try_from(bytes.len())
                    .map_err(|_| io::Error::other("Watch argument is too long"))?;
                packet.extend(length.to_le_bytes());
                packet.extend(bytes);
            }
            if packet.len() > 16 * 1024 * 1024 {
                return Err(io::Error::other("Watch argument packet is too large"));
            }
            self.write_all(&packet)
        }
    }

    impl PreparedChannel {
        pub(super) fn finish_spawn(mut self) -> io::Result<Channel> {
            self.child_request.take();
            self.child_reply.take();
            self.channel
                .take()
                .ok_or_else(|| io::Error::other("Missing watch channel"))
        }
    }

    fn remaining(deadline: Instant) -> io::Result<Duration> {
        deadline
            .checked_duration_since(Instant::now())
            .filter(|duration| !duration.is_zero())
            .ok_or_else(|| io::Error::new(io::ErrorKind::TimedOut, "Watch host timed out"))
    }

    fn wait_fd(fd: std::os::fd::RawFd, read: bool, timeout: Duration) -> io::Result<bool> {
        let events = if read { libc::POLLIN } else { libc::POLLOUT };
        let mut descriptor = libc::pollfd {
            fd,
            events,
            revents: 0,
        };
        let millis = timeout.as_millis().min(i32::MAX as u128) as i32;
        let result = unsafe { libc::poll(&mut descriptor, 1, millis) };
        if result < 0 {
            return Err(io::Error::last_os_error());
        }
        Ok(result == 1 && descriptor.revents & (events | libc::POLLHUP | libc::POLLERR) != 0)
    }

    fn write_deadline(
        mut stream: &UnixStream,
        mut bytes: &[u8],
        deadline: Instant,
    ) -> io::Result<()> {
        while !bytes.is_empty() {
            if interrupted() {
                return Err(io::Error::new(
                    io::ErrorKind::Interrupted,
                    "Watch startup interrupted",
                ));
            }
            let wait = remaining(deadline)?;
            if !wait_fd(stream.as_raw_fd(), false, wait)? {
                return Err(io::Error::new(
                    io::ErrorKind::TimedOut,
                    "Watch host write timed out",
                ));
            }
            match stream.write(bytes) {
                Ok(0) => {
                    return Err(io::Error::new(
                        io::ErrorKind::WriteZero,
                        "Watch host disconnected",
                    ));
                }
                Ok(count) => bytes = &bytes[count..],
                Err(error) if error.kind() == io::ErrorKind::WouldBlock => {}
                Err(error) if error.kind() == io::ErrorKind::Interrupted => {}
                Err(error) => return Err(error),
            }
        }
        Ok(())
    }

    fn read_deadline(
        mut stream: &UnixStream,
        mut bytes: &mut [u8],
        deadline: Instant,
    ) -> io::Result<()> {
        while !bytes.is_empty() {
            let wait = remaining(deadline)?;
            if !wait_fd(stream.as_raw_fd(), true, wait)? {
                return Err(io::Error::new(
                    io::ErrorKind::TimedOut,
                    "Watch host timed out",
                ));
            }
            let count = stream.read(bytes)?;
            if count == 0 {
                return Err(io::Error::new(
                    io::ErrorKind::UnexpectedEof,
                    "Watch host disconnected",
                ));
            }
            bytes = &mut bytes[count..];
        }
        Ok(())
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

    use std::sync::atomic::{AtomicU64, Ordering as AtomicOrdering};
    use windows_sys::Win32::Foundation::{
        CloseHandle, ERROR_IO_PENDING, ERROR_PIPE_CONNECTED, HANDLE, WAIT_FAILED, WAIT_OBJECT_0,
    };
    use windows_sys::Win32::Storage::FileSystem::{
        FILE_FLAG_OVERLAPPED, PIPE_ACCESS_DUPLEX, ReadFile, WriteFile,
    };
    use windows_sys::Win32::System::IO::{CancelIoEx, GetOverlappedResultEx, OVERLAPPED};
    use windows_sys::Win32::System::JobObjects::{
        IsProcessInJob, JOBOBJECT_BASIC_PROCESS_ID_LIST, JobObjectBasicProcessIdList,
    };
    use windows_sys::Win32::System::Pipes::PeekNamedPipe;
    use windows_sys::Win32::System::Pipes::{
        ConnectNamedPipe, CreateNamedPipeW, PIPE_READMODE_BYTE, PIPE_REJECT_REMOTE_CLIENTS,
        PIPE_TYPE_BYTE, PIPE_WAIT,
    };
    use windows_sys::Win32::System::Threading::{
        CreateEventW, OpenProcess, PROCESS_SYNCHRONIZE, PROCESS_TERMINATE, ResetEvent,
        TerminateProcess, WaitForSingleObject,
    };

    static PIPE_SEQUENCE: AtomicU64 = AtomicU64::new(0);

    pub(super) struct Channel {
        pipe: HANDLE,
        event: HANDLE,
    }

    pub(super) struct PreparedChannel {
        channel: Option<Channel>,
    }

    impl Drop for Channel {
        fn drop(&mut self) {
            unsafe {
                CloseHandle(self.pipe);
                CloseHandle(self.event);
            }
        }
    }

    impl Drop for PreparedChannel {
        fn drop(&mut self) {
            self.channel.take();
        }
    }

    impl Channel {
        pub(super) fn prepare(command: &mut Command) -> io::Result<PreparedChannel> {
            let sequence = PIPE_SEQUENCE.fetch_add(1, AtomicOrdering::Relaxed);
            let name = format!(
                "\\\\.\\pipe\\malvado-watch-{}-{sequence}",
                std::process::id()
            );
            let wide: Vec<u16> = name.encode_utf16().chain(Some(0)).collect();
            let pipe = unsafe {
                CreateNamedPipeW(
                    wide.as_ptr(),
                    PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
                    PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
                    1,
                    64 * 1024,
                    64 * 1024,
                    0,
                    std::ptr::null(),
                )
            };
            if pipe.is_null() {
                return Err(io::Error::last_os_error());
            }
            let event = unsafe { CreateEventW(std::ptr::null(), 1, 0, std::ptr::null()) };
            if event.is_null() {
                let error = io::Error::last_os_error();
                unsafe { CloseHandle(pipe) };
                return Err(error);
            }
            command.arg(format!("--watch-host={name}"));
            Ok(PreparedChannel {
                channel: Some(Channel { pipe, event }),
            })
        }

        pub(super) fn connect(self) -> io::Result<Self> {
            let channel = self;
            let mut overlapped = channel.begin_operation()?;
            let mut count = 0;
            let connected = unsafe { ConnectNamedPipe(channel.pipe, &mut overlapped) } != 0;
            if connected {
                return Ok(channel);
            }
            let error = io::Error::last_os_error();
            if error.raw_os_error() == Some(ERROR_PIPE_CONNECTED as i32) {
                return Ok(channel);
            }
            if error.raw_os_error() != Some(ERROR_IO_PENDING as i32) {
                return Err(error);
            }
            channel.finish_operation(
                false,
                &mut overlapped,
                &mut count,
                Instant::now() + RETIRE_TIMEOUT,
            )?;
            // The first H record is the host's proof that the connection is
            // usable. The pending accept itself is bounded and cancellable.
            Ok(channel)
        }

        pub(super) fn write_all(&mut self, mut bytes: &[u8]) -> io::Result<()> {
            let deadline = Instant::now() + RETIRE_TIMEOUT;
            while !bytes.is_empty() {
                let count = self.write_some(bytes, deadline)?;
                if count == 0 {
                    return Err(io::Error::new(
                        io::ErrorKind::WriteZero,
                        "Watch host disconnected",
                    ));
                }
                bytes = &bytes[count..];
            }
            Ok(())
        }

        fn write_some(&self, bytes: &[u8], deadline: Instant) -> io::Result<usize> {
            let mut overlapped = self.begin_operation()?;
            let mut count = 0;
            let length = bytes.len().min(1024 * 1024) as u32;
            let succeeded = unsafe {
                WriteFile(
                    self.pipe,
                    bytes.as_ptr() as _,
                    length,
                    &mut count,
                    &mut overlapped,
                )
            } != 0;
            self.finish_operation(succeeded, &mut overlapped, &mut count, deadline)?;
            Ok(count as usize)
        }

        pub(super) fn retirement_available(&self) -> io::Result<bool> {
            let mut available = 0;
            if unsafe {
                PeekNamedPipe(
                    self.pipe,
                    std::ptr::null_mut(),
                    0,
                    std::ptr::null_mut(),
                    &mut available,
                    std::ptr::null_mut(),
                )
            } == 0
            {
                return Err(io::Error::last_os_error());
            }
            Ok(available != 0)
        }

        pub(super) fn read_response(&mut self, deadline: Instant) -> io::Result<u8> {
            let mut byte = [0];
            self.read_deadline(&mut byte, deadline)?;
            Ok(byte[0])
        }

        pub(super) fn read_expected(&mut self, expected: u8, deadline: Instant) -> io::Result<()> {
            if self.read_response(deadline)? == expected {
                Ok(())
            } else {
                Err(io::Error::other("Unexpected watch host response"))
            }
        }

        pub(super) fn read_retired_body(&mut self, deadline: Instant) -> io::Result<i32> {
            let mut result = [0; 2];
            self.read_deadline(&mut result, deadline)?;
            Ok(i32::from(result[0]))
        }

        fn read_deadline(&mut self, mut bytes: &mut [u8], deadline: Instant) -> io::Result<()> {
            while !bytes.is_empty() {
                let mut overlapped = self.begin_operation()?;
                let mut count = 0;
                let length = bytes.len().min(1024 * 1024) as u32;
                let succeeded = unsafe {
                    ReadFile(
                        self.pipe,
                        bytes.as_mut_ptr() as _,
                        length,
                        &mut count,
                        &mut overlapped,
                    )
                } != 0;
                self.finish_operation(succeeded, &mut overlapped, &mut count, deadline)?;
                if count == 0 {
                    return Err(io::Error::new(
                        io::ErrorKind::UnexpectedEof,
                        "Watch host disconnected",
                    ));
                }
                bytes = &mut bytes[count as usize..];
            }
            Ok(())
        }

        fn begin_operation(&self) -> io::Result<OVERLAPPED> {
            if unsafe { ResetEvent(self.event) } == 0 {
                return Err(io::Error::last_os_error());
            }
            let mut overlapped: OVERLAPPED = unsafe { std::mem::zeroed() };
            overlapped.hEvent = self.event;
            Ok(overlapped)
        }

        fn finish_operation(
            &self,
            succeeded: bool,
            overlapped: &mut OVERLAPPED,
            count: &mut u32,
            deadline: Instant,
        ) -> io::Result<()> {
            if succeeded {
                return Ok(());
            }
            let error = io::Error::last_os_error();
            if error.raw_os_error() != Some(ERROR_IO_PENDING as i32) {
                return Err(error);
            }
            let wait = deadline
                .checked_duration_since(Instant::now())
                .ok_or_else(|| io::Error::new(io::ErrorKind::TimedOut, "Watch pipe timed out"))?;
            let millis = wait.as_millis().min(u32::MAX as u128) as u32;
            if unsafe { GetOverlappedResultEx(self.pipe, overlapped, count, millis, 0) } != 0 {
                return Ok(());
            }
            let error = io::Error::last_os_error();
            unsafe {
                CancelIoEx(self.pipe, overlapped);
                // OVERLAPPED is stack-owned: never return until cancellation
                // has completed or the original operation has finished.
                GetOverlappedResultEx(self.pipe, overlapped, count, u32::MAX, 0);
            }
            Err(error)
        }

        pub(super) fn start(&mut self, command: &Command) -> io::Result<()> {
            let mut packet = Vec::new();
            packet.push(b'S');
            let count = u32::try_from(command.get_args().len())
                .map_err(|_| io::Error::other("Too many watch arguments"))?;
            packet.extend(count.to_le_bytes());
            for argument in command.get_args() {
                let text = argument.to_string_lossy();
                let bytes = text.as_bytes();
                let length = u32::try_from(bytes.len())
                    .map_err(|_| io::Error::other("Watch argument is too long"))?;
                packet.extend(length.to_le_bytes());
                packet.extend(bytes);
            }
            // A bounded payload is sent only after C, when the host is known to
            // be waiting for this exact START record.
            if packet.len() > 16 * 1024 * 1024 {
                return Err(io::Error::other("Watch argument packet is too large"));
            }
            self.write_all(&packet)
        }
    }

    impl PreparedChannel {
        pub(super) fn finish_spawn(mut self) -> io::Result<Channel> {
            self.channel
                .take()
                .ok_or_else(|| io::Error::other("Missing watch channel"))
        }
    }

    fn job_process_ids(job: HANDLE) -> io::Result<Vec<usize>> {
        let mut capacity = 16usize;
        loop {
            let mut buffer = vec![
                0u8;
                std::mem::size_of::<JOBOBJECT_BASIC_PROCESS_ID_LIST>()
                    + capacity * std::mem::size_of::<usize>()
            ];
            let list = buffer.as_mut_ptr() as *mut JOBOBJECT_BASIC_PROCESS_ID_LIST;
            unsafe {
                (*list).NumberOfAssignedProcesses = capacity as u32;
                if QueryInformationJobObject(
                    job,
                    JobObjectBasicProcessIdList,
                    list as _,
                    buffer.len() as u32,
                    std::ptr::null_mut(),
                ) == 0
                {
                    return Err(io::Error::last_os_error());
                }
                let count = (*list).NumberOfProcessIdsInList as usize;
                if count <= capacity {
                    let base = std::ptr::addr_of!((*list).ProcessIdList) as *const usize;
                    return Ok(std::slice::from_raw_parts(base, count).to_vec());
                }
                capacity = (*list).NumberOfAssignedProcesses as usize + 8;
            }
        }
    }

    pub(super) fn cleanup_job_except(job: HANDLE, host_pid: u32) -> io::Result<()> {
        let deadline = Instant::now() + KILL_TIMEOUT;
        loop {
            let members = job_process_ids(job)?;
            if !members.contains(&(host_pid as usize)) {
                return Err(io::Error::other("Watch host left its Windows Job"));
            }
            if members == [host_pid as usize] {
                return Ok(());
            }
            for pid in members {
                if pid == host_pid as usize {
                    continue;
                }
                unsafe {
                    let process =
                        OpenProcess(PROCESS_TERMINATE | PROCESS_SYNCHRONIZE, 0, pid as u32);
                    if process.is_null() {
                        return Err(io::Error::last_os_error());
                    }
                    let mut member = 0;
                    // The opened handle, not a stale PID from enumeration, must
                    // prove membership before termination to avoid PID-reuse kills.
                    let verified = IsProcessInJob(process, job, &mut member) != 0 && member != 0;
                    if !verified {
                        CloseHandle(process);
                        continue;
                    }
                    let result = if TerminateProcess(process, 1) == 0 {
                        Err(io::Error::last_os_error())
                    } else {
                        let wait =
                            deadline
                                .checked_duration_since(Instant::now())
                                .ok_or_else(|| {
                                    io::Error::new(
                                        io::ErrorKind::TimedOut,
                                        "Windows Job cleanup timed out",
                                    )
                                })?;
                        match WaitForSingleObject(
                            process,
                            wait.as_millis().min(u32::MAX as u128) as u32,
                        ) {
                            WAIT_OBJECT_0 => Ok(()),
                            WAIT_FAILED => Err(io::Error::last_os_error()),
                            _ => Err(io::Error::new(
                                io::ErrorKind::TimedOut,
                                "Windows game descendant did not exit",
                            )),
                        }
                    };
                    CloseHandle(process);
                    result?;
                }
            }
            if Instant::now() >= deadline {
                return Err(io::Error::other(
                    "Retired Windows Job still has game members",
                ));
            }
            // Re-enumerate after every batch: a retiring member may have created
            // another Job member while cleanup was in progress.
            thread::sleep(WAIT_SLICE);
        }
    }
}
