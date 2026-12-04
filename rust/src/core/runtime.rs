use std::fs;
use std::io::Write;
use std::path::PathBuf;

use crate::core::paths::Paths;
use crate::core::update::sha256_file;

pub const XMEM_PROJECT_ID: &str = "victory-xmem";
pub const XMEM_EXE_NAME: &str = "victory.exe";

const XMEM_RELEASE_BASE: &str =
    "https://github.com/Dremous/VIctory-xmem-build/releases/download/nightly";
const USER_AGENT: &str = "VI-Port-Launcher/0.8";

#[derive(Clone, Debug)]
pub struct RuntimeBuild {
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

    Ok(RuntimeBuild {
        tag: "nightly".into(),
        asset_name: XMEM_EXE_NAME.into(),
        size: copied,
        sha256: actual,
        path: target,
    })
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
