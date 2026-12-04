use std::fs;
use std::path::{Path, PathBuf};
use std::process::{Child, Command};

use crate::core::adapters::{command_preview, expand_arguments, split_windows_args};
use crate::core::model::Project;
use crate::core::paths::Paths;
use crate::core::state::State;

const KNOWN_GAME_EXES: &[&str] = &[
    "game_scarlett_master.exe",
    "GTAVI.exe",
    "GTA6.exe",
    "gta6.exe",
    "GTAVI-Win64-Shipping.exe",
];

fn file_name(path: &Path) -> String {
    path.file_name()
        .and_then(|name| name.to_str())
        .unwrap_or_default()
        .to_lowercase()
}

pub fn find_game_exe(state: &State, project: &Project) -> Option<PathBuf> {
    if !state.game_exe.trim().is_empty() {
        let path = PathBuf::from(&state.game_exe);
        if path.is_file() {
            return Some(path);
        }
    }
    let dir = Path::new(&state.game_dir);
    if !dir.is_dir() {
        return None;
    }
    for name in KNOWN_GAME_EXES {
        let path = dir.join(name);
        if path.is_file() {
            return Some(path);
        }
    }
    let adapter_names: Vec<String> = project
        .adapter
        .exe_names
        .iter()
        .map(|name| name.to_lowercase())
        .collect();
    let mut candidates: Vec<PathBuf> = fs::read_dir(dir)
        .ok()?
        .flatten()
        .map(|entry| entry.path())
        .filter(|path| {
            path.extension()
                .and_then(|ext| ext.to_str())
                .is_some_and(|ext| ext.eq_ignore_ascii_case("exe"))
        })
        .filter(|path| {
            let name = file_name(path);
            !adapter_names.contains(&name) && name != "victorylauncher.exe"
        })
        .collect();
    candidates.sort();
    candidates.into_iter().next()
}

pub fn find_runtime(state: &State, project: &Project, paths: &Paths) -> Option<PathBuf> {
    if !state.runtime_path.trim().is_empty() {
        let path = PathBuf::from(&state.runtime_path);
        if path.is_file() {
            return Some(path);
        }
    }
    let mut roots = Vec::new();
    if !state.game_dir.trim().is_empty() {
        roots.push(PathBuf::from(&state.game_dir));
    }
    roots.push(paths.base.clone());
    roots.push(paths.data.join("runtime"));
    for root in roots {
        for name in &project.adapter.exe_names {
            let path = root.join(name);
            if path.is_file() {
                return Some(path);
            }
        }
    }
    None
}

pub fn is_known_runtime_name(name: &str, project: &Project) -> bool {
    project
        .adapter
        .exe_names
        .iter()
        .any(|candidate| candidate.eq_ignore_ascii_case(name))
}

pub fn build_arguments(
    state: &State,
    project: &Project,
    game_dir: &Path,
    game_exe: &Path,
) -> Vec<String> {
    let template = if state.arguments_template.trim().is_empty() {
        project.adapter.arguments_template.clone()
    } else {
        state.arguments_template.clone()
    };
    let game_dir_text = game_dir.to_string_lossy();
    let game_exe_text = game_exe.to_string_lossy();
    let game_name = game_exe
        .file_name()
        .and_then(|name| name.to_str())
        .unwrap_or_default();
    let expanded = expand_arguments(
        &template,
        &game_dir_text,
        &game_exe_text,
        game_name,
        &project.id,
        &project.name,
    );
    let mut args = split_windows_args(&expanded);
    args.extend(split_windows_args(&state.extra_args));
    args
}

pub fn command_line(
    state: &State,
    project: &Project,
    paths: &Paths,
) -> Result<(String, Vec<String>), String> {
    let runtime = find_runtime(state, project, paths).ok_or_else(|| "找不到运行库。".to_string())?;
    let game_exe = find_game_exe(state, project).unwrap_or_default();
    let game_dir = if game_exe.is_file() {
        game_exe.parent().unwrap_or(Path::new("")).to_path_buf()
    } else {
        PathBuf::from(&state.game_dir)
    };
    let args = build_arguments(state, project, &game_dir, &game_exe);
    Ok((
        command_preview(&runtime.to_string_lossy(), &args),
        args,
    ))
}

pub fn working_directory(state: &State, runtime: &Path) -> PathBuf {
    if state.working_directory.eq_ignore_ascii_case("game") && !state.game_dir.trim().is_empty() {
        return PathBuf::from(&state.game_dir);
    }
    runtime
        .parent()
        .map(Path::to_path_buf)
        .unwrap_or_else(|| PathBuf::from("."))
}

pub fn start(state: &State, project: &Project, paths: &Paths) -> Result<Child, String> {
    let runtime = find_runtime(state, project, paths).ok_or_else(|| {
        "找不到运行库，请先在启动页选择运行库。".to_string()
    })?;
    let game_exe = find_game_exe(state, project).unwrap_or_default();
    if game_exe.as_os_str().is_empty() {
        crate::core::log::warn("没有检测到游戏本体，仍按当前参数尝试启动。");
    }
    let game_dir = if game_exe.is_file() {
        game_exe.parent().unwrap_or(Path::new("")).to_path_buf()
    } else {
        PathBuf::from(&state.game_dir)
    };
    let args = build_arguments(state, project, &game_dir, &game_exe);
    let cwd = working_directory(state, &runtime);
    let mut command = Command::new(&runtime);
    command.args(&args);
    if cwd.is_dir() {
        command.current_dir(&cwd);
    }
    for line in state.extra_env.lines() {
        if let Some((key, value)) = line.split_once('=') {
            let key = key.trim();
            if !key.is_empty() {
                command.env(key, value.trim());
            }
        }
    }
    let child = command.spawn().map_err(|error| {
        format!(
            "启动失败：{error}\n运行库：{}\n工作目录：{}",
            runtime.display(),
            cwd.display()
        )
    })?;
    crate::core::log::info(&format!(
        "启动 {}，运行库 {}，参数 {:?}",
        project.id,
        runtime.display(),
        args
    ));
    Ok(child)
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::core::adapters::adapter_for;

    #[test]
    fn builds_args_from_project_template() {
        let project = Project {
            id: "kelvaroq".into(),
            name: "Kelvaroq".into(),
            adapter: adapter_for("kelvaroq", &[]),
            ..Project::default()
        };
        let state = State {
            arguments_template: "play \"{gameDir}\"".into(),
            ..State::default()
        };
        let args = build_arguments(
            &state,
            &project,
            Path::new("C:\\Game"),
            Path::new("C:\\Game\\game.exe"),
        );
        assert_eq!(args, vec!["play", "C:\\Game"]);
    }
}
