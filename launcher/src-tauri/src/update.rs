// SPDX-License-Identifier: GPL-3.0-or-later
//! Puts a newer release in place of this one. The engine (engine/self_update.py) has downloaded, checked and unpacked it
//! into `.aionios-update/new`; here its files take the places of the installed ones, which wait in `.aionios-update/old`
//! until all are in. Windows lets a running program be renamed but not overwritten, so Aionios.exe can do that to itself.
//! `recompdata` (saves, settings, mods, the built game) is not part of a release and is never touched.

use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::time::{Duration, Instant};

use crate::shortcut::PlayLock;
use crate::Paths;

/// The argument of the start that follows an update.
pub const AFTER: &str = "--updated";
const ROOM: &str = ".aionios-update";
const PROGRAM: &str = "Aionios.exe";
/// How long another program (a virus scanner, a sync tool) may hold a file before the update is given up.
const PATIENCE: Duration = Duration::from_secs(15);

/// RecompLauncher installs and updates its copies itself: it says so to what it starts, and leaves this folder behind.
pub fn kept_by_recomplauncher(p: &Paths) -> bool {
    std::env::var_os("RECOMPLAUNCHER").is_some()
        || std::env::var_os("RECOMPLAUNCHER_DATA").is_some()
        || p.app.join(".recomplauncher-tmp").is_dir()
}

fn engine(p: &Paths, sub: &str) -> Command {
    let mut c = p.engine_cmd(sub, &[]);
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        c.creation_flags(crate::CREATE_NO_WINDOW);
    }
    c.stdin(Stdio::null());
    c
}

/// The engine's answer: current, latest, newer, page and, when it can be downloaded, size.
pub fn check(p: &Paths) -> Result<serde_json::Value, String> {
    let out = engine(p, "update-check").output().map_err(|e| format!("could not start the setup engine: {e}"))?;
    let v: serde_json::Value = serde_json::from_slice(&out.stdout).map_err(|_| "the setup engine gave no answer".to_string())?;
    match v["error"].as_str() {
        Some(e) => Err(e.to_string()),
        None => Ok(v),
    }
}

/// `--check-update` and `--update`; the exit code.
pub fn cli(p: &Paths, install: bool) -> i32 {
    let fail = |e: String| { println!("error: {e}"); 1 };
    if !install {
        return match check(p) {
            Ok(v) => { println!("{v}"); 0 }
            Err(e) => fail(e),
        };
    }
    if kept_by_recomplauncher(p) {
        return fail("RecompLauncher keeps this copy up to date".into());
    }
    match engine(p, "update-fetch").status() {
        Ok(s) if s.success() => {}
        Ok(s) => return s.code().unwrap_or(1),
        Err(e) => return fail(format!("could not start the setup engine: {e}")),
    }
    if !p.app.join(ROOM).join("READY").is_file() {
        return 0; // nothing newer; the engine said so
    }
    match apply(p) {
        Ok(v) => { println!("updated to {v}"); 0 }
        Err(e) => fail(e),
    }
}

/// Swaps the files; the new version. After an error everything is as it was.
pub fn apply(p: &Paths) -> Result<String, String> {
    let _lock = PlayLock::take(&p.data).ok_or("close the game first")?;
    let room = p.app.join(ROOM);
    let version = std::fs::read_to_string(room.join("READY")).map_err(|_| "there is no complete download".to_string())?;
    swap(&p.app, &room, PATIENCE)?;
    let _ = std::fs::write(room.join("swapped"), &version);
    Ok(version)
}

fn files(root: &Path, dir: &Path, out: &mut Vec<PathBuf>) -> std::io::Result<()> {
    for e in std::fs::read_dir(dir)? {
        let e = e?;
        if e.file_type()?.is_dir() {
            files(root, &e.path(), out)?;
        } else {
            out.push(e.path().strip_prefix(root).unwrap_or(&e.path()).to_path_buf());
        }
    }
    Ok(())
}

/// Moves a file, over one that is there, and tries again while another program holds it.
fn rename(from: &Path, to: &Path, patience: Duration) -> std::io::Result<()> {
    if let Some(d) = to.parent() {
        std::fs::create_dir_all(d)?;
    }
    let until = Instant::now() + patience;
    loop {
        match std::fs::rename(from, to) {
            Err(e) if e.kind() != std::io::ErrorKind::NotFound && Instant::now() < until => std::thread::sleep(Duration::from_millis(100)),
            r => return r,
        }
    }
}

fn swap(app: &Path, room: &Path, patience: Duration) -> Result<(), String> {
    let (new, old) = (room.join("new"), room.join("old"));
    let mut list = Vec::new();
    files(&new, &new, &mut list).map_err(|e| format!("the download cannot be read: {e}"))?;
    // The program itself goes last: until then a start finds the old one, which puts things right (tidy).
    list.sort_by_key(|f| (f.as_os_str().eq_ignore_ascii_case(PROGRAM), f.clone()));
    if list.last().is_none_or(|f| !f.as_os_str().eq_ignore_ascii_case(PROGRAM)) {
        return Err("the download holds no Aionios.exe".into());
    }
    std::fs::create_dir_all(&old).map_err(|e| format!("this folder cannot be written to: {e}"))?;
    let mut done: Vec<(&PathBuf, bool)> = Vec::new(); // the file, and whether there was one before
    for f in &list {
        let here = app.join(f);
        let had = here.exists();
        let mut r = if had { rename(&here, &old.join(f), patience) } else { Ok(()) };
        if r.is_ok() {
            r = rename(&new.join(f), &here, patience);
            if r.is_err() && had {
                let _ = rename(&old.join(f), &here, patience);
            }
        }
        if let Err(e) = r {
            let mut back = true;
            for (g, had) in done.iter().rev() {
                let at = app.join(g);
                back &= if *had { rename(&old.join(g), &at, patience).is_ok() } else { std::fs::remove_file(&at).is_ok() };
            }
            let end = if back && restore(app, &old, patience) {
                let _ = std::fs::remove_dir_all(room);
                "Everything is as it was before."
            } else {
                "Some files could not be put back: start this program again, which tries once more."
            };
            return Err(format!("{} could not be replaced: {e}. {end}", f.display()));
        }
        done.push((f, had));
    }
    Ok(())
}

/// Puts back whatever is in `old`; true when nothing is left there.
fn restore(app: &Path, old: &Path, patience: Duration) -> bool {
    let mut list = Vec::new();
    if !old.is_dir() {
        return true;
    }
    if files(old, old, &mut list).is_err() {
        return false;
    }
    list.iter().map(|f| rename(&old.join(f), &app.join(f), patience).is_ok()).fold(true, |a, b| a && b)
}

/// At every start: puts the old files back after an update that was cut off (a power cut), and removes what an update
/// left. The old program may still be ending, so the removal goes on in the background for a while.
pub fn tidy(p: &Paths) {
    let room = p.app.join(ROOM);
    if !room.join("old").is_dir() {
        return; // no update, or one that is only being downloaded
    }
    if !room.join("swapped").is_file() {
        // Without the lock another launcher is in the middle of it.
        let Some(_lock) = PlayLock::take(&p.data) else { return };
        if room.join("swapped").is_file() || !restore(&p.app, &room.join("old"), PATIENCE) {
            return;
        }
    }
    std::thread::spawn(move || {
        for _ in 0..40 {
            // `swapped` goes last: while it is there, what is in `old` is not put back.
            let _ = std::fs::remove_dir_all(room.join("new"));
            if std::fs::remove_dir_all(room.join("old")).is_ok() || !room.join("old").exists() {
                let _ = std::fs::remove_dir_all(&room);
                return;
            }
            std::thread::sleep(Duration::from_millis(500));
        }
    });
}

/// Starts the program that is in place now, with what this one was started with.
pub fn start_again(p: &Paths) -> Result<(), String> {
    let args = std::env::args_os().skip(1).filter(|a| a != "--quick" && a != AFTER);
    Command::new(p.app.join(PROGRAM))
        .args(args)
        .arg(AFTER)
        .current_dir(&p.app)
        .spawn()
        .map(|_| ())
        .map_err(|e| format!("the update is in place, but it could not be started: {e}. Close this window and open Aionios.exe again"))
}

/// The page of a version. The address is put together here, so the page can only open this project's releases.
fn page(repo: &str, version: &str) -> Option<String> {
    let name = |s: &str| !s.is_empty() && s.chars().all(|c| c.is_ascii_alphanumeric() || "_.-".contains(c));
    let (owner, project) = repo.split_once('/')?;
    let digits = |s: &str| !s.is_empty() && s.chars().all(|c| c.is_ascii_digit());
    let ok = name(owner) && name(project) && version.split('.').count() == 3 && version.split('.').all(digits);
    ok.then(|| format!("https://github.com/{owner}/{project}/releases/tag/v{version}"))
}

pub fn open_page(p: &Paths, version: &str) -> Result<(), String> {
    let text = std::fs::read_to_string(p.app.join("recomplauncher.json")).map_err(|e| e.to_string())?;
    let v: serde_json::Value = serde_json::from_str(&text).map_err(|e| e.to_string())?;
    let url = page(v["repo"].as_str().unwrap_or(""), version).ok_or("there is no page for this version")?;
    Command::new("explorer").arg(url).spawn().map(|_| ()).map_err(|e| e.to_string())
}

#[cfg(test)]
mod tests {
    use super::*;

    const SHORT: Duration = Duration::from_millis(150);

    struct Dir(PathBuf);
    impl Drop for Dir {
        fn drop(&mut self) {
            let _ = std::fs::remove_dir_all(&self.0);
        }
    }

    fn put(p: PathBuf, text: &str) {
        std::fs::create_dir_all(p.parent().unwrap()).unwrap();
        std::fs::write(p, text).unwrap();
    }
    fn get(p: PathBuf) -> String {
        std::fs::read_to_string(p).unwrap_or_else(|_| "-".into())
    }

    /// An install of version 1 with version 2 downloaded beside it.
    fn install(name: &str) -> (Dir, PathBuf) {
        let app = std::env::temp_dir().join(format!("aionios-update-{}-{name}", std::process::id()));
        let _ = std::fs::remove_dir_all(&app);
        for (f, v) in [("Aionios.exe", "1"), ("engine/a.py", "1"), ("tools/python/p.dll", "1"), ("recompdata/save/s.sav", "mine")] {
            put(app.join(f), v);
        }
        let room = app.join(ROOM);
        for f in ["Aionios.exe", "engine/a.py", "engine/b.py", "tools/python/p.dll"] {
            put(room.join("new").join(f), "2");
        }
        put(room.join("READY"), "0.0.2");
        (Dir(app.clone()), app)
    }
    fn paths(app: &Path) -> Paths {
        Paths { app: app.into(), data: app.join("recompdata") }
    }
    fn versions(app: &Path) -> String {
        ["Aionios.exe", "engine/a.py", "engine/b.py", "tools/python/p.dll", "recompdata/save/s.sav"].map(|f| get(app.join(f))).join(" ")
    }
    fn wait_gone(p: PathBuf) {
        for _ in 0..50 {
            if !p.exists() { return }
            std::thread::sleep(Duration::from_millis(50));
        }
        panic!("{} is still there", p.display());
    }

    #[test]
    fn every_file_is_replaced_and_the_rest_left_alone() {
        let (_d, app) = install("all");
        assert_eq!(apply(&paths(&app)).unwrap(), "0.0.2");
        assert_eq!(versions(&app), "2 2 2 2 mine");
        tidy(&paths(&app));
        wait_gone(app.join(ROOM));
        assert_eq!(versions(&app), "2 2 2 2 mine");
    }

    #[test]
    fn a_file_in_use_puts_everything_back() {
        use std::os::windows::fs::OpenOptionsExt;
        let (_d, app) = install("held");
        // tools/... comes after engine/... : two files are in already when this one refuses
        let held = std::fs::OpenOptions::new().read(true).share_mode(1).open(app.join("tools/python/p.dll")).unwrap();
        let e = swap(&app, &app.join(ROOM), SHORT).unwrap_err();
        assert!(e.contains("p.dll") && e.contains("as it was"), "{e}");
        drop(held);
        assert_eq!(versions(&app), "1 1 - 1 mine");
        assert!(!app.join(ROOM).exists());
    }

    #[test]
    fn an_update_that_was_cut_off_is_undone_at_the_next_start() {
        let (_d, app) = install("cut");
        let room = app.join(ROOM);
        std::fs::create_dir_all(room.join("old/engine")).unwrap();
        std::fs::rename(app.join("engine/a.py"), room.join("old/engine/a.py")).unwrap();
        std::fs::rename(room.join("new/engine/a.py"), app.join("engine/a.py")).unwrap();
        tidy(&paths(&app));
        assert_eq!(versions(&app), "1 1 - 1 mine");
        wait_gone(room);
    }

    #[test]
    fn a_download_alone_changes_nothing() {
        let (_d, app) = install("only");
        tidy(&paths(&app));
        assert!(app.join(ROOM).join("READY").is_file());
        std::fs::remove_file(app.join(ROOM).join("READY")).unwrap();
        assert!(apply(&paths(&app)).is_err());
        assert_eq!(versions(&app), "1 1 - 1 mine");
    }

    #[test]
    fn not_while_the_game_runs() {
        let (_d, app) = install("busy");
        let _game = PlayLock::take(&paths(&app).data).unwrap();
        assert!(apply(&paths(&app)).is_err());
        assert_eq!(versions(&app), "1 1 - 1 mine");
    }

    #[test]
    fn only_this_projects_pages() {
        assert_eq!(page("a/b-c", "0.1.139").unwrap(), "https://github.com/a/b-c/releases/tag/v0.1.139");
        for (r, v) in [("a/b", "0.1"), ("a/b", "0.1.x"), ("a/b", "0.1.1/../.."), ("a", "0.1.1"), ("a/b?c", "0.1.1"), ("", "0.1.1")] {
            assert!(page(r, v).is_none(), "{r} {v}");
        }
    }
}
