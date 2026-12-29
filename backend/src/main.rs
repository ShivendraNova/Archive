use std::{env, io::{self, Read}, process::{Command, ExitCode, Stdio}, sync::mpsc, thread, time::Duration};

fn execute() -> io::Result<u8> {
    let mut args = env::args_os().skip(1);
    let op = args.next().unwrap_or_default();
    if !matches!(op.to_str(), Some("a" | "x" | "l" | "t")) {
        return Err(io::Error::new(io::ErrorKind::InvalidInput, "Expected a, x, l or t"));
    }
    let engine = env::current_exe()?.with_file_name("7z.exe");
    let mut cmd = Command::new(engine);
    cmd.arg(op).args(["-sccUTF-8", "-bd"]).args(args).stdin(Stdio::null());
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        cmd.creation_flags(0x08000000);
    }
    let mut child = cmd.spawn()?;
    let (tx, rx) = mpsc::channel();
    thread::spawn(move || {
        let mut b = [0];
        if io::stdin().read(&mut b).ok() == Some(1) && b[0] == 3 {
            let _ = tx.send(());
        }
    });
    loop {
        if let Some(status) = child.try_wait()? {
            return Ok(status.code().unwrap_or(2).clamp(0, 255) as u8);
        }
        if rx.try_recv().is_ok() {
            child.kill()?;
            child.wait()?;
            return Ok(255);
        }
        thread::sleep(Duration::from_millis(60));
    }
}
fn main() -> ExitCode {
    match execute() {
        Ok(code) => ExitCode::from(code),
        Err(e) => { eprintln!("Archive engine error: {e}"); ExitCode::FAILURE }
    }
}
