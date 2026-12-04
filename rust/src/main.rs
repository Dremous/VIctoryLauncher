#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]

pub use victory_launcher::core;

#[cfg(windows)]
mod ui;

fn main() {
    #[cfg(windows)]
    {
        ui::run();
    }
    #[cfg(not(windows))]
    {
        eprintln!("VI Port Launcher is a Windows application.");
    }
}
