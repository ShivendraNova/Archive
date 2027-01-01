use super::*;
use std::collections::HashSet;
use std::io::{Seek, SeekFrom};

struct Part {
    name: String,
    offset: u64,
    size: u64,
}
pub struct Container {
    file: fs::File,
    parts: Vec<Part>,
    selected: Vec<String>,
}
fn number(b: &[u8]) -> u64 {
    u32::from_le_bytes(b[..4].try_into().unwrap()) as u64
}
impl Container {
    pub fn detect(args: &[OsString]) -> io::Result<Option<Self>> {
        let Some(i) = args.iter().position(|a| a == "--") else {
            return Ok(None);
        };
        let Some(path) = args.get(i + 1) else {
            return Ok(None);
        };
        let ext = Path::new(path)
            .extension()
            .unwrap_or_default()
            .to_string_lossy()
            .to_lowercase();
        if !matches!(ext.as_str(), "nb0" | "pack" | "pak") {
            return Ok(None);
        }
        let mut file = fs::File::open(path)?;
        let length = file.metadata()?.len();
        let mut head = [0; 12];
        file.read_exact(&mut head)?;
        let pack = &head[..4] == b"PACK";
        let (count, start, base) = if pack {
            let bytes = number(&head[8..]);
            if !bytes.is_multiple_of(64) {
                return Err(invalid("Invalid PACK index"));
            }
            (bytes / 64, number(&head[4..]), 0)
        } else if ext == "nb0" && number(&head) <= 100000 {
            let count = number(&head);
            (count, 4, 4 + count * 64)
        } else {
            return Ok(None);
        };
        if count == 0 || count > 100000 || start + count * 64 > length {
            return Err(invalid("Invalid container directory"));
        }
        file.seek(SeekFrom::Start(start))?;
        let mut parts = Vec::new();
        let mut seen = HashSet::new();
        for _ in 0..count {
            let mut row = [0; 64];
            file.read_exact(&mut row)?;
            let (raw, offset, size) = if pack {
                (&row[..56], number(&row[56..]), number(&row[60..]))
            } else {
                (&row[16..], base + number(&row), number(&row[4..]))
            };
            let name = std::str::from_utf8(raw.split(|b| *b == 0).next().unwrap())
                .map_err(|_| invalid("Invalid name"))?
                .replace('\\', "/");
            if offset + size > length
                || name.split('/').any(|s| {
                    s.is_empty()
                        || s.ends_with(['.', ' '])
                        || s.chars().any(|c| c.is_control() || ":*?<>|\"".contains(c))
                })
                || !seen.insert(name.to_lowercase())
            {
                return Err(invalid("Unsafe, duplicate or out-of-range entry"));
            }
            parts.push(Part { name, offset, size });
        }
        let selected = args[i + 2..]
            .iter()
            .map(|s| s.to_string_lossy().replace('\\', "/"))
            .collect();
        Ok(Some(Self {
            file,
            parts,
            selected,
        }))
    }
    pub fn process(mut self, output: Option<&Path>, list: bool) -> io::Result<u8> {
        let (tx, rx) = mpsc::channel();
        thread::spawn(move || {
            let mut b = [0];
            if io::stdin().read_exact(&mut b).is_ok() && b[0] == 3 {
                let _ = tx.send(());
            }
        });
        let mut buffer = vec![0; 262144];
        let mut found = false;
        for part in self.parts {
            if rx.try_recv().is_ok() {
                return Ok(254);
            }
            if !self.selected.is_empty()
                && !self
                    .selected
                    .iter()
                    .any(|s| part.name == *s || part.name.starts_with(&format!("{s}/")))
            {
                continue;
            }
            found = true;
            if list {
                println!(
                    "Path = {}\nSize = {}\nPacked Size = {}\n",
                    part.name, part.size, part.size
                );
                continue;
            }
            let mut dest: Box<dyn Write> = if let Some(root) = output {
                let path = root.join(part.name);
                fs::create_dir_all(path.parent().unwrap())?;
                Box::new(fs::File::create_new(path)?)
            } else {
                Box::new(io::sink())
            };
            self.file.seek(SeekFrom::Start(part.offset))?;
            let mut left = part.size;
            while left > 0 {
                if rx.try_recv().is_ok() {
                    return Ok(254);
                }
                let n = left.min(buffer.len() as u64) as usize;
                self.file.read_exact(&mut buffer[..n])?;
                dest.write_all(&buffer[..n])?;
                left -= n as u64;
            }
            dest.flush()?;
        }
        if !found {
            return Err(invalid("No matching entries"));
        }
        Ok(0)
    }
}
