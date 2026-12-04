use std::fs;
use std::path::{Path, PathBuf};

#[derive(Clone, Debug)]
pub struct Paths {
    pub base: PathBuf,
    pub data: PathBuf,
    pub log: PathBuf,
    pub runtime: PathBuf,
    pub update: PathBuf,
    pub games: PathBuf,
}

impl Paths {
    pub fn new() -> Self {
        let base = std::env::current_exe()
            .ok()
            .and_then(|path| path.parent().map(Path::to_path_buf))
            .unwrap_or_else(|| PathBuf::from("."));
        let portable = base.join("VictoryLauncher.runtime");
        let data = portable.join("data");
        let log = portable.join("log");
        let runtime = base.clone();
        let update = data.join("update");
        let games = base.join("games");
        Self {
            base,
            data,
            log,
            runtime,
            update,
            games,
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
        for dir in [&self.data, &self.log, &self.update, &self.games] {
            let _ = fs::create_dir_all(dir);
        }
    }

    pub fn game_dir(&self, project_id: &str) -> PathBuf {
        self.games.join(project_id)
    }

    pub fn support_file(&self, stamp: &str) -> PathBuf {
        self.data.join(format!("support-{stamp}.zip"))
    }
}
