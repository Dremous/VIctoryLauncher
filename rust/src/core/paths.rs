use std::fs;
use std::path::{Path, PathBuf};

/// 便携目录布局：
///
/// ```text
/// VictoryLauncher.exe
/// runtime\<项目ID>\     每个项目独立的运行库与游戏目录
/// VictoryLauncher.runtime\
///   data\               状态、缓存、更新包
///   log\                启动器日志
/// ```
#[derive(Clone, Debug)]
pub struct Paths {
    pub base: PathBuf,
    pub data: PathBuf,
    pub log: PathBuf,
    pub runtime: PathBuf,
    pub update: PathBuf,
}

impl Paths {
    pub fn new() -> Self {
        let base = std::env::current_exe()
            .ok()
            .and_then(|path| path.parent().map(Path::to_path_buf))
            .unwrap_or_else(|| PathBuf::from("."));
        Self::from_base(base)
    }

    pub fn from_base(base: PathBuf) -> Self {
        let portable = base.join("VictoryLauncher.runtime");
        let data = portable.join("data");
        let log = portable.join("log");
        let update = data.join("update");
        let runtime = base.join("runtime");
        Self {
            base,
            data,
            log,
            runtime,
            update,
        }
    }

    pub fn state_file(&self) -> PathBuf {
        self.data.join("state.json")
    }

    pub fn cache_file(&self) -> PathBuf {
        self.data.join("portwatch.json")
    }

    pub fn launcher_log(&self) -> PathBuf {
        self.log.join("launcher.log")
    }

    pub fn ensure(&self) {
        for dir in [&self.data, &self.log, &self.update, &self.runtime] {
            let _ = fs::create_dir_all(dir);
        }
    }

    /// 每个项目只使用自己的独立目录，运行库与游戏本体都放在这里。
    pub fn project_dir(&self, project_id: &str) -> PathBuf {
        self.runtime.join(project_id)
    }

    pub fn support_file(&self, stamp: &str) -> PathBuf {
        self.data.join(format!("support-{stamp}.zip"))
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn portable_layout_keeps_projects_under_runtime() {
        let base = PathBuf::from("Launcher");
        let paths = Paths::from_base(base.clone());
        assert_eq!(paths.runtime, base.join("runtime"));
        assert_eq!(
            paths.project_dir("victory-nvidia"),
            base.join("runtime").join("victory-nvidia")
        );
        assert_eq!(
            paths.data,
            base.join("VictoryLauncher.runtime").join("data")
        );
        assert_eq!(
            paths.log,
            base.join("VictoryLauncher.runtime").join("log")
        );
    }
}
