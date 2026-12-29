use std::{env, process::{Command, ExitCode}, path::PathBuf};
fn main() -> ExitCode {
    let args: Vec<_> = env::args_os().skip(1).collect();
    if args.is_empty() { eprintln!("Missing archive operation"); return ExitCode::FAILURE; }
    let op = args[0].to_string_lossy();
    if !matches!(op.as_ref(), "a" | "x" | "l" | "t") { eprintln!("Unsupported operation"); return ExitCode::FAILURE; }
    let local = env::current_exe().unwrap_or_else(|_| PathBuf::from("archive-engine.exe")).with_file_name("7z.exe");
    let engine = if local.is_file() { local } else { PathBuf::from(r"C:\Program Files\7-Zip\7z.exe") };
    match Command::new(engine).args(&args).status() {
        Ok(s) => ExitCode::from(s.code().unwrap_or(1).clamp(0,255) as u8),
        Err(e) => { eprintln!("Cannot launch 7-Zip: {e}"); ExitCode::FAILURE }
    }
}
