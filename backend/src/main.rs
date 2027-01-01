mod container;
use std::{
    env,
    ffi::OsString,
    fs,
    io::{self, Read, Write},
    path::{Path, PathBuf},
    process::{Command, ExitCode, Stdio},
    sync::mpsc,
    thread,
    time::{Duration, SystemTime, UNIX_EPOCH},
};

struct Stage(PathBuf);
impl Drop for Stage {
    fn drop(&mut self) {
        let _ = fs::remove_dir_all(&self.0);
    }
}

struct Secret(Vec<u8>);
impl Drop for Secret {
    fn drop(&mut self) {
        self.0.fill(0);
    }
}

fn invalid(message: &'static str) -> io::Error {
    io::Error::new(io::ErrorKind::InvalidInput, message)
}

fn unique_path(parent: &Path, label: &str) -> io::Result<PathBuf> {
    let stamp = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map_err(io::Error::other)?
        .as_nanos();
    for attempt in 0..100 {
        let path = parent.join(format!(
            ".archive-{label}-{}-{stamp}-{attempt}",
            std::process::id()
        ));
        if !path.exists() {
            return Ok(path);
        }
    }
    Err(io::Error::new(
        io::ErrorKind::AlreadyExists,
        "Could not reserve a temporary path",
    ))
}

fn destination_from_args(args: &[OsString]) -> io::Result<(PathBuf, Vec<OsString>)> {
    let mut destination = None;
    let mut forwarded = Vec::with_capacity(args.len());
    let mut paths = false;
    for arg in args {
        let text = arg
            .to_str()
            .ok_or_else(|| invalid("Invalid output path encoding"))?;
        if text == "--" {
            paths = true;
            forwarded.push(arg.clone());
        } else if !paths && text.starts_with("-o") {
            let path = &text[2..];
            if path.is_empty() || destination.is_some() {
                return Err(invalid("Specify exactly one output folder"));
            }
            destination = Some(PathBuf::from(path));
        } else {
            forwarded.push(arg.clone());
        }
    }
    let path = destination.ok_or_else(|| invalid("Missing output folder"))?;
    let absolute = if path.is_absolute() {
        path
    } else {
        env::current_dir()?.join(path)
    };
    if absolute.file_name().is_none() {
        return Err(invalid("Choose a folder below a writable parent"));
    }
    Ok((absolute, forwarded))
}

fn check_destination(destination: &Path) -> io::Result<bool> {
    if !destination.parent().is_some_and(Path::is_dir) {
        return Err(invalid("Output folder parent does not exist"));
    }
    match fs::symlink_metadata(destination) {
        Ok(info) if info.file_type().is_symlink() || !info.is_dir() => {
            Err(invalid("Output path must be a regular folder"))
        }
        Ok(_) => {
            if fs::read_dir(destination)?.next().is_some() {
                return Err(invalid("Output folder must be empty"));
            }
            Ok(true)
        }
        Err(error) if error.kind() == io::ErrorKind::NotFound => Ok(false),
        Err(error) => Err(error),
    }
}

fn publish(stage: &Path, destination: &Path) -> io::Result<()> {
    if !check_destination(destination)? {
        return fs::rename(stage, destination);
    }
    let parent = destination
        .parent()
        .ok_or_else(|| invalid("Invalid output folder"))?;
    let backup = unique_path(parent, "empty")?;
    fs::rename(destination, &backup)?;
    match fs::rename(stage, destination) {
        Ok(()) => {
            let _ = fs::remove_dir(&backup);
            Ok(())
        }
        Err(error) => {
            if let Err(restore_error) = fs::rename(&backup, destination) {
                return Err(io::Error::other(format!(
                    "Could not publish extraction: {error}. Restore the empty folder from {}: {restore_error}",
                    backup.display())));
            }
            Err(error)
        }
    }
}

fn read_password() -> io::Result<Option<Secret>> {
    if env::var_os("ARCHIVE_PASSWORD_CHANNEL").as_deref() != Some(std::ffi::OsStr::new("1")) {
        return Ok(None);
    }
    let mut password = Vec::new();
    let mut byte = [0];
    loop {
        if io::stdin().read(&mut byte)? == 0 {
            return Err(invalid("Password channel closed"));
        }
        if byte[0] == b'\n' {
            break;
        }
        if password.len() == 4096 {
            password.fill(0);
            return Err(invalid("Password is too long"));
        }
        password.push(byte[0]);
    }
    if password.last() == Some(&b'\r') {
        password.pop();
    }
    if password.is_empty() {
        Ok(None)
    } else {
        Ok(Some(Secret(password)))
    }
}

fn run_engine(mut cmd: Command, password: Option<Secret>) -> io::Result<u8> {
    cmd.stdin(if password.is_some() {
        Stdio::piped()
    } else {
        Stdio::null()
    });
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        cmd.creation_flags(0x08000000);
    }
    let mut child = cmd.spawn()?;
    if let Some(secret) = password.as_ref() {
        if let Some(mut input) = child.stdin.take() {
            let _ = input.write_all(&secret.0);
            let _ = input.write_all(b"\r\n");
        }
    }
    let (tx, rx) = mpsc::channel();
    thread::spawn(move || {
        let mut byte = [0];
        if io::stdin().read(&mut byte).ok() == Some(1) && byte[0] == 3 {
            let _ = tx.send(());
        }
    });
    loop {
        if let Some(status) = child.try_wait()? {
            return Ok(status.code().unwrap_or(2).clamp(0, 255) as u8);
        }
        if rx.try_recv().is_ok() {
            let _ = child.kill();
            let _ = child.wait();
            return Ok(254);
        }
        thread::sleep(Duration::from_millis(60));
    }
}

fn execute() -> io::Result<u8> {
    let password = read_password()?;
    let mut args = env::args_os().skip(1);
    let op = args.next().unwrap_or_default();
    if !matches!(op.to_str(), Some("a" | "x" | "l" | "t")) {
        return Err(invalid("Expected a, x, l or t"));
    }
    #[cfg(windows)]
    let engine = env::current_exe()?.with_file_name("7z.exe");
    #[cfg(not(windows))]
    let engine = PathBuf::from(if Path::new("/usr/bin/7zz").is_file() {
        "/usr/bin/7zz"
    } else {
        "/usr/bin/7z"
    });
    let arguments: Vec<_> = args.collect();
    let reader = if op == "a" {
        None
    } else {
        container::Container::detect(&arguments)?
    };
    let single = arguments
        .iter()
        .position(|a| a == "--")
        .and_then(|i| arguments.get(i + 1))
        .map(Path::new)
        .filter(|p| {
            matches!(
                p.extension()
                    .and_then(|e| e.to_str())
                    .unwrap_or("")
                    .to_ascii_lowercase()
                    .as_str(),
                "bz2" | "xz" | "zst" | "lzma"
            )
        });
    if let Some(path) = arguments
        .iter()
        .position(|a| a == "--")
        .and_then(|i| arguments.get(i + 1))
        .map(Path::new)
    {
        if op != "a"
            && path
                .extension()
                .is_some_and(|e| e.eq_ignore_ascii_case("ops") || e.eq_ignore_ascii_case("ofp"))
        {
            let mut probe = Command::new(&engine);
            #[cfg(windows)]
            {
                use std::os::windows::process::CommandExt;
                probe.creation_flags(0x08000000);
            }
            let result = probe
                .args(["l", "-slt", "-bd", "--"])
                .arg(path)
                .stdin(Stdio::null())
                .output()?;
            let header = String::from_utf8_lossy(&result.stdout);
            if !result.status.success() && !header.contains("Type = ") {
                return Err(invalid(
                    "Unsupported firmware layout. No readable archive was identified.",
                ));
            }
            if header.lines().any(|line| {
                line.starts_with("Tail Size = ")
                    || line.starts_with("Offset = ")
                    || line == "WARNINGS:"
            }) {
                eprintln!("ARCHIVE_PARTIAL: Embedded files only. Full firmware is not supported.");
            }
        }
    }
    let mut cmd = Command::new(engine);
    cmd.arg(&op).arg("-sccUTF-8");
    if op == "x" {
        cmd.arg("-bsp1");
        let (destination, forwarded) = destination_from_args(&arguments)?;
        check_destination(&destination)?;
        let parent = destination
            .parent()
            .ok_or_else(|| invalid("Invalid output folder"))?;
        let stage_path = unique_path(parent, "work")?;
        fs::create_dir(&stage_path)?;
        let stage = Stage(stage_path);
        let mut output = OsString::from("-o");
        output.push(stage.0.as_os_str());
        cmd.arg(output).args(forwarded);
        let code = if let Some(r) = reader {
            r.process(Some(&stage.0), false)?
        } else {
            run_engine(cmd, password)?
        };
        if code == 0 {
            publish(&stage.0, &destination)?;
        }
        Ok(code)
    } else {
        if let Some(r) = reader {
            return r.process(None, op == "l");
        }
        if op == "l" && arguments.iter().any(|a| a == "-slt") {
            if let Some(path) = single {
                let result = cmd.arg("-bd").args(&arguments).output()?;
                io::stderr().write_all(&result.stderr)?;
                if result.status.success() && !result.stdout.windows(7).any(|w| w == b"Path = ") {
                    println!(
                        "Path = {}",
                        path.file_stem().unwrap_or_default().to_string_lossy()
                    );
                }
                io::stdout().write_all(&result.stdout)?;
                return Ok(result.status.code().unwrap_or(2) as u8);
            }
        }
        cmd.arg("-bd").args(arguments);
        run_engine(cmd, password)
    }
}

fn main() -> ExitCode {
    match execute() {
        Ok(code) => ExitCode::from(code),
        Err(error) => {
            eprintln!("Archive engine error: {error}");
            ExitCode::FAILURE
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn extraction_requires_one_output_folder() {
        assert!(destination_from_args(&["-aos".into(), "file.zip".into()]).is_err());
        assert!(destination_from_args(&["-oone".into(), "-otwo".into()]).is_err());
    }
    #[test]
    fn successful_publish_replaces_only_an_empty_folder() {
        let root = env::temp_dir().join(format!(
            "archive-test-{}-{}",
            std::process::id(),
            SystemTime::now()
                .duration_since(UNIX_EPOCH)
                .unwrap()
                .as_nanos()
        ));
        let stage = root.join("stage");
        let dest = root.join("dest");
        fs::create_dir_all(&stage).unwrap();
        fs::create_dir(&dest).unwrap();
        fs::write(stage.join("sample.txt"), b"complete").unwrap();
        publish(&stage, &dest).unwrap();
        assert_eq!(fs::read(dest.join("sample.txt")).unwrap(), b"complete");
        assert!(!stage.exists());
        fs::remove_dir_all(root).unwrap();
    }
    #[test]
    fn occupied_folder_preserves_existing_data() {
        let root = env::temp_dir().join(format!(
            "archive-test-{}-{}",
            std::process::id(),
            SystemTime::now()
                .duration_since(UNIX_EPOCH)
                .unwrap()
                .as_nanos()
        ));
        let stage = root.join("stage");
        let dest = root.join("dest");
        fs::create_dir_all(&stage).unwrap();
        fs::create_dir(&dest).unwrap();
        fs::write(dest.join("existing.txt"), b"safe").unwrap();
        assert!(publish(&stage, &dest).is_err());
        assert_eq!(fs::read(dest.join("existing.txt")).unwrap(), b"safe");
        fs::remove_dir_all(root).unwrap();
    }
}
