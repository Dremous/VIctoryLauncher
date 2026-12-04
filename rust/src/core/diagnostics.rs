use std::fs;
use std::io::Write;
use std::path::{Path, PathBuf};

use chrono::Local;
use zip::write::FileOptions;

use crate::core::launch::{find_game_exe, find_runtime};
use crate::core::model::{Catalog, Project};
use crate::core::paths::Paths;
use crate::core::state::State;
use crate::core::APP_VERSION;

pub fn build_report(
    state: &State,
    project: &Project,
    catalog: &Catalog,
    paths: &Paths,
    catalog_error: &str,
) -> String {
    let mut report = String::new();
    report.push_str(&format!("VI Port Launcher {APP_VERSION}\r\n"));
    report.push_str(&format!("生成时间：{}\r\n", crate::core::log::now_stamp()));
    report.push_str("\r\n[系统]\r\n");
    report.push_str(&crate::core::system::summary());
    report.push_str("\r\n\r\n[目录]\r\n");
    report.push_str(&format!("程序目录：{}\r\n", paths.base.display()));
    report.push_str(&format!("数据目录：{}\r\n", paths.data.display()));
    report.push_str(&format!("日志目录：{}\r\n", paths.log.display()));
    report.push_str("\r\n[状态]\r\n");
    report.push_str(&format!("项目：{}\r\n", state.project_id));
    report.push_str(&format!("运行库：{}\r\n", state.runtime_path));
    report.push_str(&format!("游戏目录：{}\r\n", state.game_dir));
    report.push_str(&format!("游戏本体：{}\r\n", state.game_exe));
    report.push_str(&format!("工作目录：{}\r\n", state.working_directory));
    report.push_str(&format!("参数模板：{}\r\n", state.arguments_template));
    report.push_str(&format!("附加参数：{}\r\n", state.extra_args));
    report.push_str(&format!("附加环境变量：{}\r\n", state.extra_env));
    report.push_str(&format!("允许自定义参数：{}\r\n", state.custom_arguments));
    report.push_str("\r\n[项目]\r\n");
    report.push_str(&format!("ID：{}\r\n", project.id));
    report.push_str(&format!("名称：{}\r\n", project.name));
    report.push_str(&format!("状态：{}\r\n", project.status));
    report.push_str(&format!("评分：{:.1} / {}\r\n", project.score.score, project.score.reached_label));
    report.push_str(&format!("可游玩：{}\r\n", project.score.playable));
    report.push_str(&format!("仓库：{}\r\n", project.repo));
    report.push_str(&format!("适配器：{}（{}）\r\n", project.adapter.label, project.adapter.id));
    report.push_str(&format!("模板：{}\r\n", project.adapter.arguments_template));
    report.push_str(&format!("GPU：{}\r\n", project.gpu.join(", ")));
    report.push_str(&format!("依据：{}\r\n", project.based_on.join(", ")));
    report.push_str("\r\n[检查]\r\n");
    let runtime = find_runtime(state, project, paths);
    report.push_str(&format!(
        "运行库：{}\r\n",
        runtime
            .as_ref()
            .map(|path| path.display().to_string())
            .unwrap_or_else(|| "未找到".into())
    ));
    let game = find_game_exe(state, project);
    report.push_str(&format!(
        "游戏本体：{}\r\n",
        game.as_ref()
            .map(|path| path.display().to_string())
            .unwrap_or_else(|| "未找到".into())
    ));
    if !state.working_directory.eq_ignore_ascii_case("game") && !state.working_directory.eq_ignore_ascii_case("runtime") {
        report.push_str(&format!("自定义工作目录：{}\r\n", state.working_directory));
    }
    report.push_str("\r\n[PortWatch]\r\n");
    report.push_str(&format!("数据源：{}\r\n", catalog.source));
    report.push_str(&format!("更新时间：{}\r\n", catalog.updated));
    report.push_str(&format!("项目数：{}\r\n", catalog.projects.len()));
    report.push_str(&format!("错误：{}\r\n", catalog_error));
    report
}

pub fn export_support(
    state: &State,
    project: &Project,
    catalog: &Catalog,
    paths: &Paths,
    report: &str,
    catalog_error: &str,
) -> Result<PathBuf, String> {
    let stamp = Local::now().format("%Y%m%d-%H%M%S").to_string();
    let target = paths.support_file(&stamp);
    if let Some(parent) = target.parent() {
        fs::create_dir_all(parent).map_err(|error| format!("创建支持包目录失败：{error}"))?;
    }
    let file = fs::File::create(&target).map_err(|error| format!("创建支持包失败：{error}"))?;
    let mut zip = zip::ZipWriter::new(file);
    let options = FileOptions::default().compression_method(zip::CompressionMethod::Deflated);

    zip.start_file("report.txt", options)
        .map_err(|error| format!("写入报告失败：{error}"))?;
    zip.write_all(report.as_bytes())
        .map_err(|error| format!("写入报告失败：{error}"))?;

    if let Ok(text) = serde_json::to_string_pretty(state) {
        zip.start_file("state.json", options)
            .map_err(|error| format!("写入状态失败：{error}"))?;
        zip.write_all(text.as_bytes())
            .map_err(|error| format!("写入状态失败：{error}"))?;
    }

    for (name, path) in [
        ("launcher.log", paths.launcher_log()),
        ("portwatch.json", paths.cache_file()),
    ] {
        if let Ok(bytes) = fs::read(&path) {
            zip.start_file(name, options)
                .map_err(|error| format!("写入 {name} 失败：{error}"))?;
            zip.write_all(&bytes)
                .map_err(|error| format!("写入 {name} 失败：{error}"))?;
        }
    }

    let system = crate::core::system::summary();
    zip.start_file("system.txt", options)
        .map_err(|error| format!("写入系统信息失败：{error}"))?;
    zip.write_all(system.as_bytes())
        .map_err(|error| format!("写入系统信息失败：{error}"))?;

    if !catalog_error.is_empty() {
        zip.start_file("portwatch-error.txt", options)
            .map_err(|error| format!("写入数据错误失败：{error}"))?;
        zip.write_all(catalog_error.as_bytes())
            .map_err(|error| format!("写入数据错误失败：{error}"))?;
    }

    let _ = project;
    zip.finish().map_err(|error| format!("完成支持包失败：{error}"))?;
    Ok(target)
}

pub fn default_support_dir(paths: &Paths) -> String {
    paths.data.display().to_string()
}

pub fn open_default(paths: &Paths) -> PathBuf {
    paths.data.clone()
}
