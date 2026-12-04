pub mod adapters;
pub mod diagnostics;
pub mod launch;
pub mod log;
pub mod model;
pub mod paths;
pub mod portwatch;
pub mod runtime;
pub mod score;
pub mod state;
pub mod system;
pub mod update;

pub const APP_NAME: &str = "VI Port Launcher";
pub const APP_VERSION: &str = env!("CARGO_PKG_VERSION");
pub const PROJECT_REPO: &str = "https://github.com/Dremous/VIctoryLauncher";
pub const PORTWATCH_SITE: &str = "https://portwatch-vi.xyz";
pub const PORTWATCH_REPO: &str = "https://github.com/4lwayz/portwatch-vi";
