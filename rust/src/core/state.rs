use std::fs;
use std::path::Path;

use serde::{Deserialize, Serialize};

#[derive(Clone, Debug, Serialize, Deserialize)]
#[serde(rename_all = "camelCase", default)]
pub struct State {
    pub runtime_path: String,
    pub game_dir: String,
    pub game_exe: String,
    pub theme: String,
    pub auto_update_check: bool,
    pub include_prereleases: bool,
    pub installed_tag: String,
    pub installed_sha256: String,
    pub installed_at: String,
    pub project_id: String,
    pub arguments_template: String,
    pub custom_arguments: bool,
    pub extra_args: String,
    pub extra_env: String,
    pub working_directory: String,
}

impl Default for State {
    fn default() -> Self {
        Self {
            runtime_path: String::new(),
            game_dir: String::new(),
            game_exe: String::new(),
            theme: "light".into(),
            auto_update_check: true,
            include_prereleases: false,
            installed_tag: String::new(),
            installed_sha256: String::new(),
            installed_at: String::new(),
            project_id: String::new(),
            arguments_template: String::new(),
            custom_arguments: false,
            extra_args: String::new(),
            extra_env: String::new(),
            working_directory: "runtime".into(),
        }
    }
}

impl State {
    pub fn load(path: &Path) -> Self {
        match fs::read_to_string(path) {
            Ok(text) => serde_json::from_str(&text).unwrap_or_else(|error| {
                crate::core::log::warn(&format!("state.json 解析失败，使用默认状态：{error}"));
                Self::default()
            }),
            Err(_) => Self::default(),
        }
    }

    pub fn save(&self, path: &Path) -> Result<(), String> {
        if let Some(parent) = path.parent() {
            fs::create_dir_all(parent).map_err(|error| format!("创建数据目录失败：{error}"))?;
        }
        let text = serde_json::to_string_pretty(self)
            .map_err(|error| format!("序列化状态失败：{error}"))?;
        fs::write(path, text).map_err(|error| format!("写入状态失败：{error}"))
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn round_trip_state() {
        let mut state = State::default();
        state.project_id = "kelvaroq".into();
        state.game_dir = "C:\\Game".into();
        state.arguments_template = "play \"{gameDir}\"".into();
        state.extra_env = "KEY=VALUE".into();
        let dir = std::env::temp_dir().join(format!("vl-state-{}", std::process::id()));
        let path = dir.join("state.json");
        state.save(&path).unwrap();
        let loaded = State::load(&path);
        assert_eq!(loaded.project_id, "kelvaroq");
        assert_eq!(loaded.working_directory, "runtime");
        assert_eq!(loaded.arguments_template, "play \"{gameDir}\"");
        let _ = std::fs::remove_dir_all(dir);
    }
}
