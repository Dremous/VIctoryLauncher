use std::fs;
use std::io::Write;
use std::path::{Path, PathBuf};

use serde_json::Value;
use sha2::{Digest, Sha256};

use crate::core::APP_VERSION;

const API: &str = "https://api.github.com/repos/Dremous/VIctoryLauncher/releases";

#[derive(Clone, Debug, Default)]
pub struct UpdateInfo {
    pub tag: String,
    pub version: String,
    pub name: String,
    pub notes: String,
    pub page_url: String,
    pub asset_name: String,
    pub download_url: String,
    pub digest: String,
    pub size: u64,
}

fn tag_version(tag: &str) -> Option<&str> {
    tag.strip_prefix("rust-v")
        .or_else(|| tag.strip_prefix('v'))
        .filter(|version| !version.is_empty())
}

fn version_numbers(tag: &str) -> Vec<u64> {
    tag_version(tag)
        .unwrap_or(tag)
        .split('.')
        .map(|part| {
            part.chars()
                .take_while(|ch| ch.is_ascii_digit())
                .collect::<String>()
                .parse()
                .unwrap_or(0)
        })
        .collect()
}

pub fn is_newer(candidate: &str, current: &str) -> bool {
    version_numbers(candidate) > version_numbers(current)
}

pub fn check_update() -> Result<Option<UpdateInfo>, String> {
    let agent = ureq::AgentBuilder::new()
        .timeout(std::time::Duration::from_secs(25))
        .build();
    let response = agent
        .get(API)
        .set("Accept", "application/vnd.github+json")
        .set("User-Agent", "VI-Port-Launcher/0.7")
        .call()
        .map_err(|error| format!("检查更新失败：{error}"))?;
    let body = response
        .into_string()
        .map_err(|error| format!("读取 release 列表失败：{error}"))?;
    let releases: Vec<Value> =
        serde_json::from_str(&body).map_err(|error| format!("解析 release 列表失败：{error}"))?;

    for release in releases {
        if release.get("draft").and_then(Value::as_bool) == Some(true) {
            continue;
        }
        let tag = release
            .get("tag_name")
            .and_then(Value::as_str)
            .unwrap_or_default()
            .to_owned();
        let Some(version) = tag_version(&tag) else {
            continue;
        };
        let version = version.to_owned();
        if !is_newer(&version, APP_VERSION) {
            continue;
        }
        let assets = release
            .get("assets")
            .and_then(Value::as_array)
            .cloned()
            .unwrap_or_default();
        let preferred = assets
            .iter()
            .find(|asset| {
                asset
                    .get("name")
                    .and_then(Value::as_str)
                    .is_some_and(|name| name.eq_ignore_ascii_case("VictoryLauncher-rs.exe"))
            })
            .or_else(|| {
                assets.iter().find(|asset| {
                    asset
                        .get("name")
                        .and_then(Value::as_str)
                        .is_some_and(|name| {
                            name.to_lowercase().ends_with(".exe")
                                && name.to_lowercase().contains("victorylauncher")
                        })
                })
            });
        let asset = preferred.ok_or_else(|| format!("{tag} 没有可用的 exe 资产。"))?;
        let asset_name = asset
            .get("name")
            .and_then(Value::as_str)
            .unwrap_or("VictoryLauncher-rs.exe")
            .to_owned();
        let download_url = asset
            .get("browser_download_url")
            .and_then(Value::as_str)
            .unwrap_or_default()
            .to_owned();
        if download_url.is_empty() {
            return Err(format!("{tag} 的资产没有下载地址。"));
        }
        return Ok(Some(UpdateInfo {
            tag: tag.clone(),
            version,
            name: release
                .get("name")
                .and_then(Value::as_str)
                .unwrap_or(&tag)
                .to_owned(),
            notes: release
                .get("body")
                .and_then(Value::as_str)
                .unwrap_or_default()
                .to_owned(),
            page_url: release
                .get("html_url")
                .and_then(Value::as_str)
                .unwrap_or_default()
                .to_owned(),
            asset_name,
            download_url,
            digest: asset
                .get("digest")
                .and_then(Value::as_str)
                .unwrap_or_default()
                .to_owned(),
            size: asset.get("size").and_then(Value::as_u64).unwrap_or(0),
        }));
    }
    Ok(None)
}

pub fn sha256_file(path: &Path) -> Result<String, String> {
    let bytes = fs::read(path).map_err(|error| format!("读取文件失败：{error}"))?;
    let mut hasher = Sha256::new();
    hasher.update(bytes);
    let digest = hasher.finalize();
    Ok(digest.iter().map(|byte| format!("{byte:02x}")).collect())
}

pub fn download_and_verify(info: &UpdateInfo, directory: &Path) -> Result<PathBuf, String> {
    fs::create_dir_all(directory).map_err(|error| format!("创建更新目录失败：{error}"))?;
    let target = directory.join(&info.asset_name);
    let agent = ureq::AgentBuilder::new()
        .timeout(std::time::Duration::from_secs(180))
        .build();
    let response = agent
        .get(&info.download_url)
        .set("User-Agent", "VI-Port-Launcher/0.7")
        .call()
        .map_err(|error| format!("下载更新失败：{error}"))?;
    let mut reader = response.into_reader();
    let mut file = fs::File::create(&target).map_err(|error| format!("创建更新文件失败：{error}"))?;
    std::io::copy(&mut reader, &mut file).map_err(|error| format!("写入更新文件失败：{error}"))?;
    let _ = file.flush();
    drop(file);

    let expected = info
        .digest
        .strip_prefix("sha256:")
        .unwrap_or(&info.digest)
        .trim()
        .to_lowercase();
    if expected.is_empty() {
        let _ = fs::remove_file(&target);
        return Err("发布资产缺少 SHA-256 digest，已拒绝安装。".into());
    }
    let actual = sha256_file(&target)?;
    if actual.as_str() != expected {
        let _ = fs::remove_file(&target);
        return Err(format!(
            "SHA-256 校验失败。\n期望：{expected}\n实际：{actual}"
        ));
    }
    Ok(target)
}

pub fn install_and_restart(new_exe: &Path) -> Result<(), String> {
    let current = std::env::current_exe().map_err(|error| format!("获取当前 exe 失败：{error}"))?;
    let backup = current.with_extension("exe.old");
    let _ = fs::remove_file(&backup);
    fs::rename(&current, &backup).map_err(|error| format!("无法腾出旧 exe：{error}"))?;
    if let Err(error) = fs::copy(new_exe, &current) {
        let _ = fs::rename(&backup, &current);
        return Err(format!("替换 exe 失败：{error}"));
    }
    let child = std::process::Command::new(&current).spawn();
    match child {
        Ok(_) => {
            let _ = fs::remove_file(&backup);
            Ok(())
        }
        Err(error) => {
            let _ = fs::remove_file(&current);
            let _ = fs::rename(&backup, &current);
            Err(format!("重启新版本失败：{error}"))
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn compares_versions() {
        assert!(is_newer("0.7.0", "0.6.1"));
        assert!(is_newer("0.7.1", "0.7.0"));
        assert!(!is_newer("0.7.0", "0.7.0"));
        assert!(!is_newer("0.6.1", "0.7.0"));
        assert!(is_newer("0.10.0", "0.9.0"));
    }

    #[test]
    fn reads_both_release_tag_formats() {
        assert_eq!(tag_version("v0.8.5"), Some("0.8.5"));
        assert_eq!(tag_version("rust-v0.8.5"), Some("0.8.5"));
        assert_eq!(tag_version("0.8.5"), None);
        assert!(is_newer("v0.8.6", "0.8.5"));
    }
}
