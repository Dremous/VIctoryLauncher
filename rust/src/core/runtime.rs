use std::fs;
use std::io::Write;
use std::path::{Path, PathBuf};

use serde_json::{json, Value};

use crate::core::model::Project;
use crate::core::paths::Paths;
use crate::core::update::sha256_file;

pub const XMEM_PROJECT_ID: &str = "victory-xmem";
pub const XMEM_EXE_NAME: &str = "victory.exe";

const XMEM_RELEASE_BASE: &str =
    "https://github.com/Dremous/VIctory-xmem-build/releases/download/nightly";
const USER_AGENT: &str = "VI-Port-Launcher/0.8";

#[derive(Clone, Debug)]
pub struct RuntimeBuild {
    pub project_id: String,
    pub tag: String,
    pub asset_name: String,
    pub size: u64,
    pub sha256: String,
    pub path: PathBuf,
}

fn github_get(agent: &ureq::Agent, url: &str) -> Result<ureq::Response, String> {
    agent
        .get(url)
        .set("User-Agent", USER_AGENT)
        .set("Accept", "application/octet-stream")
        .set("Cache-Control", "no-cache")
        .set("Pragma", "no-cache")
        .call()
        .map_err(|error| format!("请求失败：{error}"))
}

fn parse_checksum(text: &str, file_name: &str) -> Option<String> {
    for line in text.lines() {
        let mut parts = line.split_whitespace();
        let hash = parts.next()?.trim();
        let name = parts.next()?.trim_start_matches('*');
        if name.eq_ignore_ascii_case(file_name)
            && hash.len() == 64
            && hash.chars().all(|ch| ch.is_ascii_hexdigit())
        {
            return Some(hash.to_ascii_lowercase());
        }
    }
    None
}

#[derive(Clone, Debug)]
pub struct ProjectCheck {
    pub project_id: String,
    pub tag: String,
    pub up_to_date: bool,
    pub message: String,
}

#[derive(Clone, Debug)]
struct ReleaseAsset {
    name: String,
    url: String,
    size: u64,
    digest: Option<String>,
}

#[derive(Clone, Debug)]
struct ReleaseInfo {
    tag: String,
    assets: Vec<ReleaseAsset>,
}

fn exe_name(project: &Project) -> String {
    project
        .adapter
        .exe_names
        .first()
        .cloned()
        .unwrap_or_else(|| "victory.exe".to_string())
}

fn latest_release(agent: &ureq::Agent, repo: &str) -> Result<ReleaseInfo, String> {
    let url = format!("https://api.github.com/repos/{repo}/releases/latest");
    let response = agent
        .get(&url)
        .set("User-Agent", USER_AGENT)
        .set("Accept", "application/vnd.github+json")
        .set("X-GitHub-Api-Version", "2022-11-28")
        .call()
        .map_err(|error| format!("读取 Release 失败：{error}"))?;
    let body = response
        .into_string()
        .map_err(|error| format!("读取 Release 内容失败：{error}"))?;
    let value: Value =
        serde_json::from_str(&body).map_err(|error| format!("解析 Release JSON 失败：{error}"))?;
    let tag = value
        .get("tag_name")
        .and_then(Value::as_str)
        .unwrap_or("unknown")
        .to_string();
    let assets = value
        .get("assets")
        .and_then(Value::as_array)
        .map(|items| {
            items
                .iter()
                .filter_map(|asset| {
                    Some(ReleaseAsset {
                        name: asset.get("name")?.as_str()?.to_string(),
                        url: asset.get("browser_download_url")?.as_str()?.to_string(),
                        size: asset.get("size").and_then(Value::as_u64).unwrap_or(0),
                        digest: asset
                            .get("digest")
                            .and_then(Value::as_str)
                            .map(str::to_string),
                    })
                })
                .collect()
        })
        .unwrap_or_default();
    Ok(ReleaseInfo { tag, assets })
}

fn asset_sha256(asset: &ReleaseAsset) -> Option<String> {
    let digest = asset.digest.as_deref()?.trim();
    let hash = digest.strip_prefix("sha256:").unwrap_or(digest).trim();
    if hash.len() == 64 && hash.chars().all(|ch| ch.is_ascii_hexdigit()) {
        Some(hash.to_ascii_lowercase())
    } else {
        None
    }
}

fn choose_asset<'a>(release: &'a ReleaseInfo, project: &Project) -> Option<&'a ReleaseAsset> {
    let exe = exe_name(project);
    if let Some(asset) = release
        .assets
        .iter()
        .find(|asset| asset.name.eq_ignore_ascii_case(&exe))
    {
        return Some(asset);
    }
    if let Some(asset) = release
        .assets
        .iter()
        .find(|asset| asset.name.to_ascii_lowercase().ends_with(".zip"))
    {
        return Some(asset);
    }
    release.assets.iter().find(|asset| {
        let name = asset.name.to_ascii_lowercase();
        name.ends_with(".exe") && !name.ends_with(".pdb")
    })
}

fn download_asset(agent: &ureq::Agent, asset: &ReleaseAsset, temp: &Path) -> Result<u64, String> {
    let response = github_get(agent, &asset.url)?;
    let expected_size = if asset.size > 0 {
        asset.size
    } else {
        response
            .header("Content-Length")
            .and_then(|value| value.parse::<u64>().ok())
            .unwrap_or(0)
    };
    let mut reader = response.into_reader();
    let mut file = fs::File::create(temp).map_err(|error| format!("创建临时文件失败：{error}"))?;
    let copied =
        std::io::copy(&mut reader, &mut file).map_err(|error| format!("下载程序失败：{error}"))?;
    file.flush()
        .map_err(|error| format!("刷新程序文件失败：{error}"))?;
    drop(file);
    if expected_size > 0 && copied != expected_size {
        let _ = fs::remove_file(temp);
        return Err(format!(
            "下载不完整：期望 {expected_size} 字节，实际 {copied} 字节。"
        ));
    }
    Ok(copied)
}

fn extract_exe_from_zip(zip_path: &Path, out_path: &Path, project: &Project) -> Result<(), String> {
    let file = fs::File::open(zip_path).map_err(|error| format!("打开压缩包失败：{error}"))?;
    let mut archive =
        zip::ZipArchive::new(file).map_err(|error| format!("读取压缩包失败：{error}"))?;
    let exe = exe_name(project).to_ascii_lowercase();
    let mut preferred = None;
    let mut fallback = None;
    for index in 0..archive.len() {
        let name = archive
            .by_index(index)
            .map_err(|error| format!("读取压缩包条目失败：{error}"))?
            .name()
            .to_string();
        let file_name = Path::new(&name)
            .file_name()
            .and_then(|value| value.to_str())
            .unwrap_or("")
            .to_ascii_lowercase();
        if file_name == exe {
            preferred = Some(index);
            break;
        }
        let is_exe = file_name.ends_with(".exe")
            && !file_name.ends_with(".pdb")
            && !file_name.ends_with(".exe.old");
        if fallback.is_none() && is_exe {
            fallback = Some(index);
        }
    }
    let index = preferred
        .or(fallback)
        .ok_or_else(|| "压缩包中没有找到可用的 victory.exe。".to_string())?;
    let mut entry = archive
        .by_index(index)
        .map_err(|error| format!("读取程序条目失败：{error}"))?;
    if entry.is_dir() {
        return Err("压缩包中的程序条目是目录。".to_string());
    }
    let mut output =
        fs::File::create(out_path).map_err(|error| format!("创建临时程序失败：{error}"))?;
    std::io::copy(&mut entry, &mut output).map_err(|error| format!("解压程序失败：{error}"))?;
    output
        .flush()
        .map_err(|error| format!("刷新解压文件失败：{error}"))?;
    Ok(())
}

fn write_build_manifest(
    dir: &Path,
    project_id: &str,
    tag: &str,
    asset_name: &str,
    size: u64,
    sha256: &str,
    source: &str,
) {
    let value = json!({
        "project_id": project_id,
        "tag": tag,
        "asset": asset_name,
        "size": size,
        "sha256": sha256,
        "source": source,
        "installed_at": chrono::Utc::now().to_rfc3339(),
    });
    let _ = fs::write(
        dir.join("BUILD.json"),
        serde_json::to_string_pretty(&value).unwrap_or_default(),
    );
}

fn read_build_manifest(dir: &Path) -> Option<Value> {
    let text = fs::read_to_string(dir.join("BUILD.json")).ok()?;
    serde_json::from_str(&text).ok()
}

fn manifest_tag(dir: &Path) -> Option<String> {
    read_build_manifest(dir)?
        .get("tag")?
        .as_str()
        .map(str::to_string)
}

pub fn local_build_summary(paths: &Paths, project: &Project) -> String {
    let dir = paths.runtime_dir(&project.id);
    let target = dir.join(exe_name(project));
    if !target.is_file() {
        return "未下载".to_string();
    }
    let size = fs::metadata(&target)
        .map(|meta| meta.len() as f64 / 1024.0 / 1024.0)
        .unwrap_or(0.0);
    match manifest_tag(&dir) {
        Some(tag) => format!("已下载 · {tag} · {size:.1} MB"),
        None => format!("已下载 · {size:.1} MB"),
    }
}

fn check_xmem_runtime(paths: &Paths) -> Result<ProjectCheck, String> {
    let agent = ureq::AgentBuilder::new()
        .timeout(std::time::Duration::from_secs(30))
        .build();
    let sums_url = format!("{XMEM_RELEASE_BASE}/SHA256SUMS.txt");
    let sums = github_get(&agent, &sums_url)?
        .into_string()
        .map_err(|error| format!("读取 SHA256SUMS 失败：{error}"))?;
    let expected = parse_checksum(&sums, XMEM_EXE_NAME)
        .ok_or_else(|| "SHA256SUMS.txt 中没有 victory.exe 的校验值。".to_string())?;
    let target = paths.runtime_dir(XMEM_PROJECT_ID).join(XMEM_EXE_NAME);
    if !target.is_file() {
        return Ok(ProjectCheck {
            project_id: XMEM_PROJECT_ID.into(),
            tag: "nightly".into(),
            up_to_date: false,
            message: format!(
                "尚未下载；远端 nightly 可用（SHA-256 {}…）",
                &expected[..12.min(expected.len())]
            ),
        });
    }
    let actual = sha256_file(&target)?;
    let up_to_date = actual == expected;
    let message = if up_to_date {
        "已是最新：nightly".to_string()
    } else {
        format!(
            "发现新构建：nightly（本地 {}…，远端 {}…）",
            &actual[..12.min(actual.len())],
            &expected[..12.min(expected.len())]
        )
    };
    Ok(ProjectCheck {
        project_id: XMEM_PROJECT_ID.into(),
        tag: "nightly".into(),
        up_to_date,
        message,
    })
}

pub fn check_project_runtime(paths: &Paths, project: &Project) -> Result<ProjectCheck, String> {
    if project.id == XMEM_PROJECT_ID {
        return check_xmem_runtime(paths);
    }
    if project.source_only {
        return Err("这个项目只有源码，没有提供可下载的构建。".to_string());
    }
    if project.repo.trim().is_empty() {
        return Err("这个项目没有公开仓库，无法检测下载。".to_string());
    }
    let agent = ureq::AgentBuilder::new()
        .timeout(std::time::Duration::from_secs(30))
        .build();
    let release = latest_release(&agent, project.repo.trim())?;
    let dir = paths.runtime_dir(&project.id);
    let target = dir.join(exe_name(project));
    if !target.is_file() {
        return Ok(ProjectCheck {
            project_id: project.id.clone(),
            tag: release.tag.clone(),
            up_to_date: false,
            message: format!("尚未下载；远端最新为 {}。", release.tag),
        });
    }
    let actual = sha256_file(&target)?;
    let remote_hash = choose_asset(&release, project).and_then(asset_sha256);
    let local_tag = manifest_tag(&dir);
    let up_to_date = if let Some(expected) = remote_hash {
        actual == expected
    } else {
        local_tag.as_deref() == Some(release.tag.as_str())
    };
    let message = if up_to_date {
        format!("已是最新：{}", release.tag)
    } else if let Some(local) = local_tag {
        format!("发现更新：{} → {}", local, release.tag)
    } else {
        format!(
            "发现更新：远端 {}；本地已有程序但没有构建记录。",
            release.tag
        )
    };
    Ok(ProjectCheck {
        project_id: project.id.clone(),
        tag: release.tag,
        up_to_date,
        message,
    })
}

pub fn download_project_runtime(paths: &Paths, project: &Project) -> Result<RuntimeBuild, String> {
    if project.id == XMEM_PROJECT_ID {
        return download_xmem_runtime(paths);
    }
    if project.source_only {
        return Err("这个项目只有源码，没有提供可下载的构建。".to_string());
    }
    if project.repo.trim().is_empty() {
        return Err("这个项目没有公开仓库，无法下载程序。".to_string());
    }
    let agent = ureq::AgentBuilder::new()
        .timeout(std::time::Duration::from_secs(300))
        .build();
    let release = latest_release(&agent, project.repo.trim())?;
    let asset = choose_asset(&release, project)
        .ok_or_else(|| format!("发布 {} 中没有 victory.exe 或可解压的程序包。", release.tag))?;
    let dir = paths.runtime_dir(&project.id);
    fs::create_dir_all(&dir).map_err(|error| format!("创建程序目录失败：{error}"))?;
    let asset_file = Path::new(&asset.name)
        .file_name()
        .and_then(|value| value.to_str())
        .unwrap_or("build.bin");
    let temp = dir.join(format!("{asset_file}.download"));
    let _ = fs::remove_file(&temp);
    let copied = download_asset(&agent, asset, &temp)?;
    if let Some(expected) = asset_sha256(asset) {
        let actual = sha256_file(&temp)?;
        if actual != expected {
            let _ = fs::remove_file(&temp);
            return Err(format!(
                "SHA-256 校验失败。\n期望：{expected}\n实际：{actual}"
            ));
        }
    }

    let exe = exe_name(project);
    let target = dir.join(&exe);
    let lower = asset.name.to_ascii_lowercase();
    let exe_temp = dir.join(format!("{exe}.download"));
    let exe_size;
    if lower.ends_with(".zip") {
        let _ = fs::remove_file(&exe_temp);
        extract_exe_from_zip(&temp, &exe_temp, project)?;
        let _ = fs::remove_file(&temp);
        replace_runtime(&exe_temp, &target)?;
        exe_size = fs::metadata(&target).map(|meta| meta.len()).unwrap_or(0);
    } else if lower.ends_with(".exe") {
        exe_size = copied;
        replace_runtime(&temp, &target)?;
    } else {
        let _ = fs::remove_file(&temp);
        return Err(format!(
            "发布资产 {} 不是 exe 或 zip，暂不支持。",
            asset.name
        ));
    }
    let sha256 = sha256_file(&target)?;
    write_build_manifest(
        &dir,
        &project.id,
        &release.tag,
        &asset.name,
        exe_size,
        &sha256,
        &project.repo,
    );
    Ok(RuntimeBuild {
        project_id: project.id.clone(),
        tag: release.tag,
        asset_name: exe,
        size: exe_size,
        sha256,
        path: target,
    })
}

fn replace_runtime(temp: &std::path::Path, target: &std::path::Path) -> Result<(), String> {
    let backup = target.with_extension("exe.old");
    let had_target = target.is_file();
    if backup.is_file() {
        fs::remove_file(&backup).map_err(|error| format!("清理旧运行库备份失败：{error}"))?;
    }
    if had_target {
        fs::rename(target, &backup)
            .map_err(|error| format!("无法替换正在运行的 victory.exe，请先关闭游戏：{error}"))?;
    }
    match fs::rename(temp, target) {
        Ok(()) => {
            let _ = fs::remove_file(&backup);
            Ok(())
        }
        Err(error) => {
            if had_target {
                let _ = fs::rename(&backup, target);
            }
            let _ = fs::remove_file(temp);
            Err(format!("写入运行库失败：{error}"))
        }
    }
}

pub fn download_xmem_runtime(paths: &Paths) -> Result<RuntimeBuild, String> {
    let agent = ureq::AgentBuilder::new()
        .timeout(std::time::Duration::from_secs(300))
        .build();
    let sums_url = format!("{XMEM_RELEASE_BASE}/SHA256SUMS.txt");
    let sums = github_get(&agent, &sums_url)?
        .into_string()
        .map_err(|error| format!("读取 SHA256SUMS 失败：{error}"))?;
    let expected = parse_checksum(&sums, XMEM_EXE_NAME)
        .ok_or_else(|| "SHA256SUMS.txt 中没有 victory.exe 的校验值。".to_string())?;

    let dir = paths.runtime_dir(XMEM_PROJECT_ID);
    fs::create_dir_all(&dir).map_err(|error| format!("创建运行库目录失败：{error}"))?;
    let temp = dir.join("victory.exe.download");
    let _ = fs::remove_file(&temp);

    let exe_url = format!("{XMEM_RELEASE_BASE}/{XMEM_EXE_NAME}");
    let response = github_get(&agent, &exe_url)?;
    let expected_size = response
        .header("Content-Length")
        .and_then(|value| value.parse::<u64>().ok())
        .unwrap_or(0);
    let mut reader = response.into_reader();
    let mut file = fs::File::create(&temp).map_err(|error| format!("创建临时文件失败：{error}"))?;
    let copied = std::io::copy(&mut reader, &mut file)
        .map_err(|error| format!("下载运行库失败：{error}"))?;
    file.flush()
        .map_err(|error| format!("刷新运行库文件失败：{error}"))?;
    drop(file);

    if expected_size > 0 && copied != expected_size {
        let _ = fs::remove_file(&temp);
        return Err(format!(
            "下载不完整：期望 {expected_size} 字节，实际 {copied} 字节。"
        ));
    }

    let actual = sha256_file(&temp)?;
    if actual != expected {
        let _ = fs::remove_file(&temp);
        return Err(format!(
            "SHA-256 校验失败。\n期望：{expected}\n实际：{actual}"
        ));
    }

    let target = dir.join(XMEM_EXE_NAME);
    replace_runtime(&temp, &target)?;
    let _ = fs::write(dir.join("SHA256SUMS.txt"), &sums);

    let build = RuntimeBuild {
        project_id: XMEM_PROJECT_ID.into(),
        tag: "nightly".into(),
        asset_name: XMEM_EXE_NAME.into(),
        size: copied,
        sha256: actual,
        path: target,
    };
    write_build_manifest(
        &dir,
        XMEM_PROJECT_ID,
        &build.tag,
        &build.asset_name,
        build.size,
        &build.sha256,
        "Dremous/VIctory-xmem-build",
    );
    Ok(build)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_sha256sums_for_victory_exe() {
        let text = "afbeb10ac45336bba3bee8230f5e6db8b63b3d1a835565c5e0472a557bc05d07  victory.exe\ncd3af0e9d9b8ce7e1465cadd42c1feaa8fe4ab55f3a1b8d5ddde5ade58975aed  victory.pdb\n";
        assert_eq!(
            parse_checksum(text, "victory.exe").as_deref(),
            Some("afbeb10ac45336bba3bee8230f5e6db8b63b3d1a835565c5e0472a557bc05d07")
        );
        assert_eq!(parse_checksum(text, "missing.exe"), None);
    }

    #[test]
    fn rejects_malformed_checksum() {
        assert_eq!(
            parse_checksum("not-a-hash  victory.exe", "victory.exe"),
            None
        );
        assert_eq!(parse_checksum("abc  victory.exe", "victory.exe"), None);
    }

    #[test]
    #[ignore]
    fn downloads_xmem_nightly() {
        use crate::core::paths::Paths;
        let base = std::env::temp_dir().join(format!("vl-xmem-{}", std::process::id()));
        let paths = Paths::from_base(base.clone());
        let build = download_xmem_runtime(&paths).unwrap();
        assert!(build.path.is_file());
        assert_eq!(build.asset_name, "victory.exe");
        assert!(build.size > 1_000_000);
        let _ = fs::remove_dir_all(base);
    }
}
