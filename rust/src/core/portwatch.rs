use std::fs;
use std::io;
use std::path::Path;
use std::time::Duration;

use serde_json::Value;

use crate::core::adapters::adapter_for;
use crate::core::model::{Catalog, Project, Score};
use crate::core::score::{score, ScoreInput};

const SNAPSHOT: &str = include_str!("../../assets/portwatch.json");
const LAB_SNAPSHOT: &str = include_str!("../../assets/lab_builds.json");
const LAB_SOURCE: &str = "https://portwatch-vi.xyz/api/lab/builds";
const COMMUNITY_SNAPSHOT: &str = include_str!("../../assets/community.json");
const COMMUNITY_SOURCES: [(&str, &str); 2] = [
    (
        "jsDelivr",
        "https://cdn.jsdelivr.net/gh/4lwayz/portwatch-vi@main/data/community.json",
    ),
    (
        "portwatch-vi.xyz",
        "https://portwatch-vi.xyz/data/community.json",
    ),
];
const SOURCES: [(&str, &str); 2] = [
    (
        "jsDelivr",
        "https://cdn.jsdelivr.net/gh/4lwayz/portwatch-vi@main/data/tracker.json",
    ),
    (
        "raw.githubusercontent.com",
        "https://raw.githubusercontent.com/4lwayz/portwatch-vi/main/data/tracker.json",
    ),
];

fn str_value(value: Option<&Value>) -> String {
    match value {
        Some(Value::String(text)) => text.clone(),
        Some(Value::Number(number)) => number.to_string(),
        _ => String::new(),
    }
}

fn number_value(value: Option<&Value>) -> f64 {
    match value {
        Some(Value::Number(number)) => number.as_f64().unwrap_or(0.0),
        Some(Value::String(text)) => text.parse().unwrap_or(0.0),
        _ => 0.0,
    }
}

fn bool_value(value: Option<&Value>) -> bool {
    match value {
        Some(Value::Bool(flag)) => *flag,
        Some(Value::Number(number)) => number.as_f64().unwrap_or(0.0) != 0.0,
        _ => false,
    }
}

fn strings(value: Option<&Value>) -> Vec<String> {
    match value {
        Some(Value::Array(items)) => items
            .iter()
            .filter_map(|item| match item {
                Value::String(text) => Some(text.clone()),
                _ => None,
            })
            .collect(),
        Some(Value::String(text)) => vec![text.clone()],
        _ => Vec::new(),
    }
}

fn nested<'a>(value: &'a Value, key: &str) -> Option<&'a Value> {
    value.get(key).filter(|item| !item.is_null())
}

fn slug(text: &str) -> String {
    let mut out = String::new();
    let mut gap = false;
    for ch in text.chars() {
        if ch.is_ascii_alphanumeric() {
            if gap && !out.is_empty() {
                out.push('-');
            }
            out.push(ch.to_ascii_lowercase());
            gap = false;
        } else {
            gap = true;
        }
    }
    out
}

fn ladder(value: &Value, key: &str) -> f64 {
    match value.get(key) {
        Some(Value::Bool(true)) => 1.0,
        Some(Value::Number(number)) => number.as_f64().unwrap_or(0.0).clamp(0.0, 1.0),
        _ => 0.0,
    }
}

fn stability(gta: &Value) -> f64 {
    match gta.get("stability") {
        Some(Value::Number(number)) => number.as_f64().unwrap_or(0.0).clamp(0.0, 1.0),
        Some(Value::String(label)) => match label.as_str() {
            "stable" => 1.0,
            "rarely" => 0.8,
            "sometimes" => 0.55,
            "often" => 0.25,
            _ => 0.0,
        },
        _ => 0.0,
    }
}

fn status_for(value: &Value, repo: &str) -> (String, String) {
    let nuked = value
        .get("nuked")
        .filter(|item| item.is_object() || item.as_bool() == Some(true));
    if nuked.is_some() {
        let note = nuked
            .and_then(|item| item.get("note"))
            .and_then(Value::as_str)
            .unwrap_or_default();
        let detail = if !note.is_empty() {
            note.to_owned()
        } else {
            let code = value
                .get("stats")
                .and_then(|stats| stats.get("missingStatus"))
                .and_then(Value::as_i64)
                .unwrap_or(0);
            match code {
                451 => "仓库因 DMCA 被 GitHub 下架（HTTP 451）。".into(),
                404 => "仓库或账号已被删除（HTTP 404）。".into(),
                _ => "项目已停止公开。".into(),
            }
        };
        return ("已下架".into(), detail);
    }
    if repo.trim().is_empty() {
        return (
            "无公开仓库".into(),
            "没有公开代码仓库，只能在作者发布的地方获取。".into(),
        );
    }
    let null = Value::Null;
    let stats = value.get("stats").unwrap_or(&null);
    if bool_value(stats.get("missing")) {
        let code = number_value(stats.get("missingStatus")) as i64;
        let detail = match code {
            451 => "GitHub 返回 HTTP 451，仓库因法律要求不可用。".into(),
            404 => "GitHub 返回 HTTP 404，仓库或账号不存在。".into(),
            _ => "GitHub 仓库当前不可访问。".into(),
        };
        return ("仓库不可用".into(), detail);
    }
    if bool_value(stats.get("archived")) {
        return ("已归档".into(), "仓库已归档，仍可阅读代码。".into());
    }
    ("公开".into(), "公开仓库可用。".into())
}

fn parse_project(value: &Value) -> Option<Project> {
    let id = str_value(value.get("id"));
    if id.trim().is_empty() {
        return None;
    }
    let repo = str_value(value.get("repo"));
    let gta = nested(value, "gta").cloned().unwrap_or(Value::Null);
    let stats = nested(value, "stats").cloned().unwrap_or(Value::Null);
    let groundwork = nested(value, "groundwork").cloned().unwrap_or(Value::Null);
    let proof = nested(value, "proof").cloned().unwrap_or(Value::Null);
    let based_on = strings(value.get("basedOn"));
    let (status, status_detail) = status_for(value, &repo);

    let input = ScoreInput {
        loader: number_value(groundwork.get("loader")),
        shaders: number_value(groundwork.get("shaders")),
        graphics: number_value(groundwork.get("graphics")),
        proven: number_value(groundwork.get("proven")),
        loads: ladder(&gta, "loads"),
        boots: ladder(&gta, "boots"),
        menu: ladder(&gta, "menu"),
        world: ladder(&gta, "world"),
        playable: ladder(&gta, "playable"),
        story: number_value(gta.get("story")).clamp(0.0, 1.0),
        render: number_value(gta.get("render")).clamp(0.0, 1.0),
        fps: number_value(gta.get("fps")),
        stability: stability(&gta),
        manual_score: value
            .get("manualScore")
            .and_then(Value::as_f64)
            .filter(|score| score.is_finite()),
    };

    let mut project = Project {
        id: id.clone(),
        name: {
            let name = str_value(value.get("name"));
            if name.is_empty() {
                id.clone()
            } else {
                name
            }
        },
        repo: repo.clone(),
        summary: str_value(value.get("summary")),
        approach: str_value(value.get("approach")),
        target: str_value(value.get("target")),
        tier: str_value(value.get("tier")),
        gpu: strings(value.get("gpu")),
        highlights: strings(value.get("highlights")),
        blockers: strings(value.get("blockers")),
        based_on: based_on.clone(),
        nuked: value
            .get("nuked")
            .is_some_and(|item| item.is_object() || item.as_bool() == Some(true)),
        archived: bool_value(stats.get("archived")),
        missing: bool_value(stats.get("missing")),
        has_public_repo: !repo.trim().is_empty(),
        stars: number_value(stats.get("stars")) as i64,
        missing_status: number_value(stats.get("missingStatus")) as i64,
        status,
        status_detail,
        proof_label: str_value(proof.get("label")),
        proof_url: str_value(proof.get("url")),
        assessed_at: str_value(value.get("assessedAt")),
        verification: str_value(value.get("verification")),
        fps: number_value(gta.get("fps")),
        story: number_value(gta.get("story")).clamp(0.0, 1.0),
        render: number_value(gta.get("render")).clamp(0.0, 1.0),
        stability: stability(&gta),
        score: score(input),
        adapter: adapter_for(&id, &based_on),
        source_only: false,
        ..Project::default()
    };
    if !project.adapter.known && project.is_victory_family() {
        project.adapter = adapter_for("victory-nvidia", &[]);
    }
    Some(project)
}

fn parse_candidate(value: &Value) -> Option<Project> {
    let repo = str_value(value.get("repo"));
    let name = {
        let name = str_value(value.get("name"));
        if name.is_empty() {
            repo.rsplit('/').next().unwrap_or_default().to_owned()
        } else {
            name
        }
    };
    if name.trim().is_empty() && repo.trim().is_empty() {
        return None;
    }
    let mut id = slug(&name);
    if id.is_empty() {
        id = slug(&repo);
    }
    if id.is_empty() {
        return None;
    }
    let description = str_value(value.get("description"));
    let stars = number_value(value.get("stars")) as i64;
    let substance = number_value(value.get("substance"));
    let signals = strings(value.get("signals"));
    let mut highlights = signals;
    highlights.push(format!(
        "PortWatch 候选：substance {:.0}，{} stars",
        substance, stars
    ));
    let proof_url = if repo.starts_with("http") {
        repo.clone()
    } else if repo.contains("gitlab.com") {
        format!("https://{repo}")
    } else if repo.trim().is_empty() {
        String::new()
    } else {
        format!("https://github.com/{repo}")
    };

    Some(Project {
        id,
        name,
        repo,
        summary: description,
        approach: "PortWatch 候选项目".into(),
        target: "GTA VI (Windows)".into(),
        tier: "candidate".into(),
        highlights,
        blockers: vec!["尚未进入 PortWatch 主榜，实际兼容性和可玩性未验证。".into()],
        has_public_repo: true,
        stars,
        status: "公开".into(),
        status_detail: format!(
            "PortWatch 候选（substance {:.0}），尚未进入主榜；仓库公开，实际运行结果未由 PortWatch 验证。",
            substance
        ),
        proof_label: "候选仓库".into(),
        proof_url,
        assessed_at: str_value(value.get("foundAt")),
        verification: "PortWatch candidate".into(),
        adapter: adapter_for("victory-nvidia", &[]),
        source_only: false,
        ..Project::default()
    })
}

fn supplemental_projects() -> Vec<Project> {
    vec![Project {
        id: "victory-xmem".into(),
        name: "VIctory-xmem".into(),
        repo: "lobomfz/VIctory-xmem".into(),
        summary: "VIctory 的 AMD 内存映射分支：用打过补丁的 RADV 把游戏内存直接映射到 GPU，"
            .to_string()
            + "减少每帧的显存拷贝。Dremous/VIctory-xmem-build 提供 Windows x86_64 每日构建，"
            + "可在启动页直接下载 victory.exe。",
        approach: "AMD GPU memory mapping; Windows nightly".into(),
        target: "GTA VI (AMD)".into(),
        tier: "nightly".into(),
        gpu: vec!["AMD".into()],
        highlights: vec![
            "AMD 内存映射的 VIctory 分支".into(),
            "每日构建提供 Windows x86_64 victory.exe".into(),
            "运行库可从启动页直接下载并校验 SHA-256".into(),
        ],
        based_on: vec!["marvis".into()],
        has_public_repo: true,
        status: "公开".into(),
        status_detail: "Windows 每日构建可下载；实际兼容性取决于 AMD 显卡和驱动，下载后仍需在启动页检查运行库。".into(),
        adapter: adapter_for("victory-xmem", &["marvis".into()]),
        source_only: false,
        ..Project::default()
    }]
}

fn lab_repo_override(id: &str) -> Option<&'static str> {
    match id {
        // PortWatch lists Darner without a repo because the GitHub copy is an
        // unofficial mirror, but that mirror is the public build users can
        // download.
        "darner" => Some("tyr0nsur/Darner"),
        _ => None,
    }
}

fn lab_family_id(id: &str, name: &str, repo: &str) -> bool {
    let lower = format!("{id} {name} {repo}").to_ascii_lowercase();
    if lower.contains("victory") || lower.contains("re-victory") {
        return true;
    }
    // Builds whose repo name does not mention VIctory but whose upstream is a
    // VIctory fork. Keep the list explicit so unrelated compatibility layers
    // never leak into the Victory-only project library.
    matches!(
        id,
        "nvictory"
            | "revictory"
            | "revictory-rdna3"
            | "kilo-nvidia"
            | "darner"
            | "linkoarts-build"
            | "hitman-v7"
            | "northstar"
            | "vktory"
            | "valhalla-xmem"
    )
}

pub fn parse_lab_builds(json: &str) -> Vec<Project> {
    let root: Value = match serde_json::from_str(json) {
        Ok(value) => value,
        Err(_) => return Vec::new(),
    };
    let Some(builds) = root.get("builds").and_then(Value::as_array) else {
        return Vec::new();
    };
    builds
        .iter()
        .filter_map(|build| {
            let id = str_value(build.get("id"));
            let name = str_value(build.get("name"));
            let mut repo = str_value(build.get("repo"));
            let mut mirrored = false;
            if repo.trim().is_empty() {
                if let Some(mirror) = lab_repo_override(&id) {
                    repo = mirror.to_string();
                    mirrored = true;
                }
            }
            if id.trim().is_empty() || !lab_family_id(&id, &name, &repo) {
                return None;
            }
            if str_value(build.get("status")) != "testing" {
                return None;
            }
            let testers = number_value(build.get("testers")) as i64;
            let endorsements = number_value(build.get("endorse_points")) as i64;
            let has_repo = !repo.trim().is_empty();
            let adapter = adapter_for(&id, &["victory".into()]);
            Some(Project {
                id,
                name: if name.trim().is_empty() {
                    repo.clone()
                } else {
                    name
                },
                repo: repo.clone(),
                summary: "PortWatch Lab 中已开放测试的 VIctory 系构建。".into(),
                approach: "PortWatch Lab 社区构建".into(),
                target: "GTA VI (Xbox Series)".into(),
                tier: "lab".into(),
                highlights: vec![
                    "PortWatch Lab 已开放测试".into(),
                    format!("{testers} 位测试者 · {endorsements} 个背书点"),
                ],
                status: if has_repo { "公开" } else { "无公开仓库" }.into(),
                status_detail: if mirrored {
                    "PortWatch Lab 已开放测试；使用社区公开镜像仓库的 Release 作为运行库。".into()
                } else if has_repo {
                    "PortWatch Lab 已开放测试；可下载仓库公开的 Release 作为运行库。".into()
                } else {
                    "PortWatch Lab 已开放测试，但作者没有提供公开代码仓库。".into()
                },
                score: Score {
                    score: 0.0,
                    reached_key: "lab".into(),
                    reached_label: "PortWatch Lab 开放测试".into(),
                    playable: true,
                },
                adapter,
                has_public_repo: has_repo,
                source_only: !has_repo,
                ..Project::default()
            })
        })
        .collect()
}

fn infer_vendors(project: &Project) -> Vec<String> {
    if !project.gpu.is_empty() {
        return project.gpu.clone();
    }
    let lower = format!(
        "{} {} {} {} {}",
        project.id, project.name, project.repo, project.target, project.summary
    )
    .to_ascii_lowercase();
    let mut out = Vec::new();
    if lower.contains("nvidia") || lower.contains("geforce") || lower.contains("rtx") {
        out.push("NVIDIA".into());
    }
    if lower.contains("amd")
        || lower.contains("radeon")
        || lower.contains("rx5")
        || lower.contains("rx6")
        || lower.contains("rx7")
        || lower.contains("rx9")
        || lower.contains("rdna")
    {
        out.push("AMD".into());
    }
    if lower.contains("intel") || lower.contains("arc") {
        out.push("Intel".into());
    }
    out
}

fn infer_platforms(project: &Project) -> Vec<String> {
    let lower = format!(
        "{} {} {} {}",
        project.id, project.name, project.target, project.summary
    )
    .to_ascii_lowercase();
    let mut out = Vec::new();
    if lower.contains("linux") || lower.contains("proton") || lower.contains("steam deck") {
        out.push("Linux".into());
    }
    if lower.contains("windows") || lower.contains("win64") || lower.contains("win32") {
        out.push("Windows".into());
    }
    if out.is_empty() {
        out.push("Windows".into());
    }
    out
}

fn ranked_keys(map: &serde_json::Map<String, Value>) -> Vec<String> {
    let mut items: Vec<(String, i64)> = map
        .iter()
        .map(|(key, value)| {
            (
                key.clone(),
                number_value(value.get("reports")) as i64,
            )
        })
        .collect();
    items.sort_by(|left, right| right.1.cmp(&left.1).then_with(|| left.0.cmp(&right.0)));
    items.into_iter().map(|(key, _)| key).collect()
}

fn reached_label(reached: &str) -> String {
    match reached {
        "playable" => "可游玩".into(),
        "world" => "可进入世界".into(),
        "menu" => "可进入菜单".into(),
        "boots" => "可启动".into(),
        "loads" => "可加载".into(),
        other => other.to_string(),
    }
}

fn apply_community(project: &mut Project, value: &Value) {
    let gta = value.get("gta").cloned().unwrap_or(Value::Null);
    let fps = number_value(gta.get("fps"));
    if fps > 0.0 {
        project.fps = fps;
    }
    let render = number_value(gta.get("render"));
    if render > 0.0 {
        project.render = render.clamp(0.0, 1.0);
    }
    let vram = number_value(gta.get("vramGb"));
    if vram > 0.0 {
        project.vram_gb = vram;
    }
    let ram = number_value(gta.get("ramGb"));
    if ram > 0.0 {
        project.ram_gb = ram;
    }
    if let Some(lab) = value.get("lab") {
        let lab_score = number_value(lab.get("score"));
        if lab_score > 0.0 {
            project.lab_score = Some(lab_score);
            project.score.score = lab_score;
            project.score.reached_key = "lab".into();
            project.score.reached_label = reached_label(&str_value(lab.get("reached")));
            project.score.playable = bool_value(lab.get("playable"));
        }
    }
    if let Some(by_vendor) = value.get("byVendor").and_then(Value::as_object) {
        let vendors = ranked_keys(by_vendor);
        if !vendors.is_empty() {
            project.vendors = vendors.clone();
            project.gpu = vendors;
        }
    }
    if let Some(by_os) = value.get("byOs").and_then(Value::as_object) {
        let platforms = ranked_keys(by_os);
        if !platforms.is_empty() {
            project.platforms = platforms;
        }
    }
    if project.vendors.is_empty() {
        project.vendors = infer_vendors(project);
    }
    if project.platforms.is_empty() {
        project.platforms = infer_platforms(project);
    }
}

fn merge_community(catalog: &mut Catalog, json: &str) {
    let root: Value = match serde_json::from_str(json) {
        Ok(value) => value,
        Err(_) => return,
    };
    let Some(builds) = root.get("builds").and_then(Value::as_object) else {
        return;
    };
    for project in &mut catalog.projects {
        let value = builds
            .get(&project.id)
            .or_else(|| {
                builds
                    .iter()
                    .find(|(key, _)| key.eq_ignore_ascii_case(&project.id))
                    .map(|(_, value)| value)
            })
            .cloned();
        if let Some(value) = value {
            apply_community(project, &value);
        }
        if project.vendors.is_empty() {
            project.vendors = infer_vendors(project);
        }
        if project.platforms.is_empty() {
            project.platforms = infer_platforms(project);
        }
    }
}

fn merge_lab_projects(catalog: &mut Catalog, json: &str) {
    for project in parse_lab_builds(json) {
        let exists = catalog.projects.iter().any(|item| {
            item.id.eq_ignore_ascii_case(&project.id)
                || (!project.repo.is_empty() && item.repo.eq_ignore_ascii_case(&project.repo))
        });
        if !exists {
            catalog.projects.push(project);
        }
    }
}

pub fn parse_catalog(json: &str, source: &str) -> Catalog {
    let mut catalog = Catalog {
        source: source.into(),
        ..Catalog::default()
    };
    let root: Value = match serde_json::from_str(json) {
        Ok(value) => value,
        Err(error) => {
            catalog.error = format!("PortWatch 数据解析失败：{error}");
            return catalog;
        }
    };
    catalog.updated = str_value(root.get("updated"));
    if let Some(efforts) = root.get("efforts").and_then(Value::as_array) {
        catalog.projects = efforts
            .iter()
            .filter_map(parse_project)
            .filter(Project::is_victory_family)
            .collect();
        if let Some(candidates) = root.get("candidates").and_then(Value::as_array) {
            for candidate in candidates.iter().filter_map(parse_candidate) {
                if !candidate.is_victory_family() {
                    continue;
                }
                let exists = catalog.projects.iter().any(|item| {
                    item.id.eq_ignore_ascii_case(&candidate.id)
                        || (!item.repo.is_empty()
                            && item.repo.eq_ignore_ascii_case(&candidate.repo))
                });
                if !exists {
                    catalog.projects.push(candidate);
                }
            }
        }
        catalog.projects.sort_by(|left, right| {
            right
                .score
                .score
                .total_cmp(&left.score.score)
                .then_with(|| right.stars.cmp(&left.stars))
        });
        // The tracker's ignored/candidate lists drop some source-only Victory
        // branches. Keep the hand-curated ones visible without inventing scores.
        if root.get("site").is_some() {
            for project in supplemental_projects() {
                let exists = catalog.projects.iter().any(|item| {
                    item.id == project.id || item.repo.eq_ignore_ascii_case(&project.repo)
                });
                if !exists {
                    catalog.projects.push(project);
                }
            }
        }
    } else {
        catalog.error = "PortWatch 数据缺少 efforts 数组。".into();
    }
    catalog
}

fn lab_cache_path(cache_path: &Path) -> std::path::PathBuf {
    cache_path.with_file_name("portwatch-lab.json")
}

fn read_lab_json(cache_path: &Path) -> String {
    let path = lab_cache_path(cache_path);
    fs::read_to_string(path).unwrap_or_else(|_| LAB_SNAPSHOT.to_string())
}

fn save_lab_json(cache_path: &Path, json: &str) {
    let path = lab_cache_path(cache_path);
    if let Some(parent) = path.parent() {
        let _ = fs::create_dir_all(parent);
    }
    if let Err(error) = fs::write(&path, json) {
        crate::core::log::warn(&format!("写入 PortWatch Lab 缓存失败：{error}"));
    }
}

fn fetch_lab_json(agent: &ureq::Agent, cache_path: &Path) -> String {
    match agent
        .get(LAB_SOURCE)
        .set("User-Agent", "VI-Port-Launcher/0.8")
        .set("Cache-Control", "no-cache")
        .call()
    {
        Ok(response) => match response.into_string() {
            Ok(json) => {
                if parse_lab_builds(&json).is_empty() {
                    read_lab_json(cache_path)
                } else {
                    save_lab_json(cache_path, &json);
                    json
                }
            }
            Err(error) => {
                crate::core::log::warn(&format!("读取 PortWatch Lab 数据失败：{error}"));
                read_lab_json(cache_path)
            }
        },
        Err(error) => {
            crate::core::log::warn(&format!("请求 PortWatch Lab 数据失败：{error}"));
            read_lab_json(cache_path)
        }
    }
}

fn community_cache_path(cache_path: &Path) -> std::path::PathBuf {
    cache_path.with_file_name("portwatch-community.json")
}

fn read_community_json(cache_path: &Path) -> String {
    let path = community_cache_path(cache_path);
    fs::read_to_string(path).unwrap_or_else(|_| COMMUNITY_SNAPSHOT.to_string())
}

fn community_valid(json: &str) -> bool {
    serde_json::from_str::<Value>(json)
        .ok()
        .and_then(|root| root.get("builds").and_then(Value::as_object).map(|builds| !builds.is_empty()))
        .unwrap_or(false)
}

fn save_community_json(cache_path: &Path, json: &str) {
    let path = community_cache_path(cache_path);
    if let Some(parent) = path.parent() {
        let _ = fs::create_dir_all(parent);
    }
    if let Err(error) = fs::write(&path, json) {
        crate::core::log::warn(&format!("写入 PortWatch 社区缓存失败：{error}"));
    }
}

fn fetch_community_json(agent: &ureq::Agent, cache_path: &Path) -> String {
    let mut errors = Vec::new();
    for (source, url) in COMMUNITY_SOURCES {
        match agent
            .get(url)
            .set("User-Agent", "VI-Port-Launcher/0.8")
            .set("Cache-Control", "no-cache")
            .call()
        {
            Ok(response) => match response.into_string() {
                Ok(json) => {
                    if community_valid(&json) {
                        save_community_json(cache_path, &json);
                        return json;
                    }
                    errors.push(format!("{source} 返回的数据不完整"));
                }
                Err(error) => errors.push(format!("{source} 读取失败：{error}")),
            },
            Err(error) => errors.push(format!("{source} 请求失败：{error}")),
        }
    }
    crate::core::log::warn(&format!("读取 PortWatch 社区数据失败：{}", errors.join("；")));
    read_community_json(cache_path)
}

pub fn load_snapshot() -> Catalog {
    let mut catalog = parse_catalog(SNAPSHOT, "内置快照");
    merge_lab_projects(&mut catalog, LAB_SNAPSHOT);
    merge_community(&mut catalog, COMMUNITY_SNAPSHOT);
    catalog.from_snapshot = true;
    catalog
}

pub fn load_cache(path: &Path) -> Option<Catalog> {
    let json = fs::read_to_string(path).ok()?;
    let mut catalog = parse_catalog(&json, "本地缓存");
    if catalog.projects.is_empty() {
        return None;
    }
    merge_lab_projects(&mut catalog, &read_lab_json(path));
    merge_community(&mut catalog, &read_community_json(path));
    catalog.from_cache = true;
    Some(catalog)
}

pub fn save_cache(path: &Path, json: &str) -> io::Result<()> {
    if let Some(parent) = path.parent() {
        fs::create_dir_all(parent)?;
    }
    fs::write(path, json)
}

pub fn fetch_catalog(cache_path: &Path) -> Catalog {
    let agent = ureq::AgentBuilder::new()
        .timeout(Duration::from_secs(30))
        .build();
    let mut errors = Vec::new();

    for (source, url) in SOURCES {
        match agent
            .get(url)
            .set("User-Agent", "VI-Port-Launcher/0.7")
            .call()
        {
            Ok(response) => match response.into_string() {
                Ok(json) => {
                    let mut catalog = parse_catalog(&json, source);
                    if !catalog.projects.is_empty() {
                        merge_lab_projects(&mut catalog, &fetch_lab_json(&agent, cache_path));
                        merge_community(&mut catalog, &fetch_community_json(&agent, cache_path));
                        if let Err(error) = save_cache(cache_path, &json) {
                            crate::core::log::warn(&format!("写入 PortWatch 缓存失败：{error}"));
                        }
                        return catalog;
                    }
                    errors.push(format!("{source} 返回了空目录"));
                }
                Err(error) => errors.push(format!("{source} 读取失败：{error}")),
            },
            Err(error) => errors.push(format!("{source} 请求失败：{error}")),
        }
    }

    if let Some(catalog) = load_cache(cache_path) {
        let mut catalog = catalog;
        catalog.error = errors.join("；");
        return catalog;
    }

    let mut catalog = load_snapshot();
    catalog.error = errors.join("；");
    catalog
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn bundled_snapshot_parses() {
        let catalog = load_snapshot();
        assert!(catalog.projects.len() >= 30);
        assert!(catalog
            .projects
            .iter()
            .any(|project| project.id == "victory-rx580"));
        assert!(catalog
            .projects
            .iter()
            .any(|project| project.id == "kilo-nvidia"));
        assert!(!catalog
            .projects
            .iter()
            .any(|project| project.id == "longroad"));
        let xmem = catalog
            .projects
            .iter()
            .find(|project| project.id == "victory-xmem")
            .expect("victory-xmem in snapshot");
        assert!(xmem.fps > 19.0);
        assert!(xmem.vram_gb > 12.0);
        assert!(xmem.ram_gb > 17.0);
        assert!(xmem.vendors.iter().any(|value| value == "AMD"));
        assert!(xmem.platforms.iter().any(|value| value == "Linux"));
        assert!(xmem.lab_score.unwrap_or_default() > 70.0);
        let darner = catalog
            .projects
            .iter()
            .find(|project| project.id == "darner")
            .expect("darner in snapshot");
        assert_eq!(darner.repo, "tyr0nsur/Darner");
        assert!(!darner.source_only);
        assert!(darner.score.score > 70.0);
        assert!(catalog
            .projects
            .iter()
            .any(|project| project.id == "victory-xmem"));
        assert!(catalog
            .projects
            .iter()
            .any(|project| project.id == "dexnom"));
        assert!(catalog
            .projects
            .iter()
            .any(|project| project.id == "lnx-victory"));
        assert!(catalog.error.is_empty());
    }

    #[test]
    fn nuked_is_not_defaulted_for_every_project() {
        let catalog = load_snapshot();
        let nuked = catalog
            .projects
            .iter()
            .filter(|project| project.nuked)
            .count();
        assert_eq!(nuked, 9);
        assert_eq!(
            catalog
                .projects
                .iter()
                .filter(|project| project.status == "已下架")
                .count(),
            9
        );
        let kelvaroq = catalog
            .projects
            .iter()
            .find(|project| project.id == "kelvaroq")
            .expect("kelvaroq in snapshot");
        assert_ne!(kelvaroq.status, "已下架");
        assert!(!kelvaroq.nuked);
    }

    #[test]
    fn missing_nuked_object_is_not_a_status() {
        let json = r#"{
            "updated":"now",
            "efforts":[
                {"id":"victory-public","name":"VIctory Public","repo":"owner/repo","gta":{"loads":1,"playable":1}},
                {"id":"victory-gone","name":"VIctory Gone","repo":"owner/gone","nuked":{"note":"DMCA"},"stats":{"missingStatus":451}},
                {"id":"victory-private","name":"VIctory Private","repo":null}
            ]
        }"#;
        let catalog = parse_catalog(json, "test");
        assert_eq!(catalog.projects.len(), 3);
        let public = catalog
            .projects
            .iter()
            .find(|p| p.id == "victory-public")
            .unwrap();
        let gone = catalog
            .projects
            .iter()
            .find(|p| p.id == "victory-gone")
            .unwrap();
        let private = catalog
            .projects
            .iter()
            .find(|p| p.id == "victory-private")
            .unwrap();
        assert_eq!(public.status, "公开");
        assert_eq!(gone.status, "已下架");
        assert_eq!(private.status, "无公开仓库");
    }

    #[test]
    fn summary_only_victory_forks_are_included() {
        let json = r#"{
            "updated":"now",
            "efforts":[
                {"id":"dexnom","name":"DexNom","repo":"DexNom/VIctory","summary":"DexNom Runtime, a fork of VIctory for AMD Radeon."},
                {"id":"keylime","name":"keylime","repo":"ethan00013/keylime","summary":"A C++ runtime written from scratch, not a VIctory or XCL fork."}
            ]
        }"#;
        let catalog = parse_catalog(json, "test");
        assert_eq!(catalog.projects.len(), 1);
        let project = &catalog.projects[0];
        assert_eq!(project.id, "dexnom");
        assert!(
            project.adapter.known,
            "summary-only fork should get the Victory adapter"
        );
        assert_eq!(project.adapter.id, "victory");
    }

    #[test]
    fn darner_uses_public_mirror_repo() {
        let json = r#"{
            "builds":[
                {"id":"darner","name":"Darner","repo":null,"status":"testing","testers":4,"endorse_points":2}
            ]
        }"#;
        let builds = parse_lab_builds(json);
        let darner = builds.iter().find(|project| project.id == "darner").unwrap();
        assert_eq!(darner.repo, "tyr0nsur/Darner");
        assert!(darner.has_public_repo);
        assert!(!darner.source_only);
    }

    #[test]
    fn victory_candidates_are_parsed() {
        let json = r#"{
            "updated":"now",
            "efforts":[],
            "candidates":[
                {"name":"LNX-victory","repo":"Linox-IDK/LNX-victory","description":"VIctory fork for 8 GB NVIDIA cards.","stars":25,"substance":98,"signals":["Rust","tests"]},
                {"name":"keylime","repo":"ethan00013/keylime","description":"A runtime written from scratch, not a VIctory fork."}
            ]
        }"#;
        let catalog = parse_catalog(json, "test");
        assert_eq!(catalog.projects.len(), 1);
        let project = &catalog.projects[0];
        assert_eq!(project.id, "lnx-victory");
        assert_eq!(project.tier, "candidate");
        assert_eq!(project.status, "公开");
        assert!(project.has_public_repo);
        assert_eq!(project.stars, 25);
        assert!(project.adapter.known);
        assert_eq!(project.adapter.id, "victory");
    }
}
