use std::fs;
use std::path::{Path, PathBuf};
use std::process::{Child, Command};

use crate::core::adapters::{command_preview, expand_arguments, split_windows_args};
use crate::core::model::Project;
use crate::core::paths::Paths;
use crate::core::state::State;

pub const GAME_EXE_NAME: &str = "game_scarlett_master.exe";

pub fn find_game_exe(paths: &Paths) -> Option<PathBuf> {
    let path = paths.game_dir().join(GAME_EXE_NAME);
    path.is_file().then_some(path)
}

pub fn find_runtime(project: &Project, paths: &Paths) -> Option<PathBuf> {
    let root = paths.runtime_dir(&project.id);
    for name in &project.adapter.exe_names {
        let path = root.join(name);
        if path.is_file() {
            return Some(path);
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

fn missing_runtime(project: &Project) -> String {
    format!(
        "找不到运行库。请把 {} 放到 runtime\\{}。",
        project.adapter.exe_names.join(" / "),
        project.id
    )
}

pub fn command_line(
    state: &State,
    project: &Project,
    paths: &Paths,
) -> Result<(String, Vec<String>), String> {
    if project.source_only {
        return Err("仅源码分支，不能直接启动；请打开仓库按 README 构建。".into());
    }
    let runtime = find_runtime(project, paths).ok_or_else(|| missing_runtime(project))?;
    let game_exe = find_game_exe(paths).unwrap_or_default();
    let game_dir = paths.game_dir();
    let args = build_arguments(state, project, &game_dir, &game_exe);
    Ok((
        command_preview(&runtime.to_string_lossy(), &args),
        args,
    ))
}

pub fn working_directory(
    state: &State,
    project: &Project,
    _runtime: &Path,
    paths: &Paths,
) -> PathBuf {
    if state.working_directory.eq_ignore_ascii_case("game") {
        return paths.game_dir();
    }
    paths.runtime_dir(&project.id)
}

fn darner_config(project: &Project, paths: &Paths, runtime: &Path) -> Option<PathBuf> {
    if project.id != "darner" {
        return None;
    }
    let game_dir = paths.game_dir();
    if !game_dir.is_dir() {
        return None;
    }
    let dir = runtime.parent()?;
    let config = dir.join("launcher-darner.toml");
    let game_dir = game_dir.to_string_lossy().replace('\\', "\\\\");
    let text = format!("[paths]\ngame_dir = \"{game_dir}\"\n");
    if fs::read_to_string(&config).ok().as_deref() != Some(text.as_str()) {
        fs::write(&config, text)
            .map_err(|error| crate::core::log::warn(&format!("写入 Darner 配置失败：{error}")))
            .ok()?;
    }
    Some(config)
}

pub fn start(state: &State, project: &Project, paths: &Paths) -> Result<Child, String> {
    if project.source_only {
        return Err("仅源码分支，不能直接启动；请打开仓库按 README 构建。".into());
    }
    let runtime = find_runtime(project, paths).ok_or_else(|| missing_runtime(project))?;
    let game_exe = find_game_exe(paths).unwrap_or_default();
    if game_exe.as_os_str().is_empty() {
        crate::core::log::warn("没有检测到游戏本体，仍按当前参数尝试启动。");
    }
    let game_dir = paths.game_dir();
    let args = build_arguments(state, project, &game_dir, &game_exe);
    let cwd = working_directory(state, project, &runtime, paths);
    let mut command = Command::new(&runtime);
    command.args(&args);
    if let Some(config) = darner_config(project, paths, &runtime) {
        command.env("DARNER_GAME_DIR", &game_dir);
        command.env("DARNER_CONFIG", config);
    }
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
    use std::fs;

    use crate::core::adapters::adapter_for;

    #[test]
    fn builds_args_from_project_template() {
        let project = Project {
            id: "victory-nvidia".into(),
            name: "VIctory-NVIDIA".into(),
            adapter: adapter_for("victory-nvidia", &[]),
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

    #[test]
    fn darner_uses_its_own_exe_and_game_config() {
        let base = std::env::temp_dir().join(format!("vl-darner-{}", std::process::id()));
        let paths = Paths::from_base(base.clone());
        let project = Project {
            id: "darner".into(),
            name: "Darner".into(),
            adapter: adapter_for("darner", &[]),
            ..Project::default()
        };
        let runtime_dir = paths.runtime_dir(&project.id);
        fs::create_dir_all(&runtime_dir).unwrap();
        let runtime = runtime_dir.join("darner.exe");
        fs::write(&runtime, b"stub").unwrap();
        let game_dir = paths.game_dir();
        fs::create_dir_all(&game_dir).unwrap();
        fs::write(game_dir.join(GAME_EXE_NAME), b"stub").unwrap();

        assert_eq!(find_runtime(&project, &paths), Some(runtime.clone()));
        let (preview, args) = command_line(&State::default(), &project, &paths).unwrap();
        assert!(preview.contains("darner.exe"));
        assert!(args.is_empty());
        let config = darner_config(&project, &paths, &runtime).unwrap();
        let text = fs::read_to_string(config).unwrap();
        assert!(text.contains("[paths]"));
        assert!(text.contains("games"));

        let _ = fs::remove_dir_all(base);
    }

    #[test]
    fn selects_project_runtime_and_shared_game() {
        let base = std::env::temp_dir().join(format!("vl-launch-{}", std::process::id()));
        let paths = Paths::from_base(base.clone());
        let project = Project {
            id: "marvis".into(),
            name: "VIctory".into(),
            adapter: adapter_for("marvis", &[]),
            ..Project::default()
        };
        let runtime_dir = paths.runtime_dir(&project.id);
        fs::create_dir_all(&runtime_dir).unwrap();
        let runtime = runtime_dir.join("victory.exe");
        fs::write(&runtime, b"stub").unwrap();

        let game_dir = paths.game_dir();
        fs::create_dir_all(&game_dir).unwrap();
        let game = game_dir.join(GAME_EXE_NAME);
        fs::write(&game, b"stub").unwrap();

        assert_eq!(find_runtime(&project, &paths), Some(runtime));
        assert_eq!(find_game_exe(&paths), Some(game));
        let other = Project {
            id: "victory-nvidia".into(),
            adapter: adapter_for("victory-nvidia", &[]),
            ..Project::default()
        };
        assert!(find_runtime(&other, &paths).is_none());

        let _ = fs::remove_dir_all(base);
    }
}
