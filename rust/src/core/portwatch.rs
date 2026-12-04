use std::fs;
use std::io;
use std::path::Path;
use std::time::Duration;

use serde_json::Value;

use crate::core::adapters::adapter_for;
use crate::core::model::{Catalog, Project};
use crate::core::score::{score, ScoreInput};

const SNAPSHOT: &str = include_str!("../../assets/portwatch.json");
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

    Some(Project {
        id: id.clone(),
        name: {
            let name = str_value(value.get("name"));
            if name.is_empty() { id.clone() } else { name }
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
        catalog
            .projects
            .sort_by(|left, right| {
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
                let exists = catalog
                    .projects
                    .iter()
                    .any(|item| item.id == project.id || item.repo.eq_ignore_ascii_case(&project.repo));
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

pub fn load_snapshot() -> Catalog {
    let mut catalog = parse_catalog(SNAPSHOT, "内置快照");
    catalog.from_snapshot = true;
    catalog
}

pub fn load_cache(path: &Path) -> Option<Catalog> {
    let json = fs::read_to_string(path).ok()?;
    let mut catalog = parse_catalog(&json, "本地缓存");
    if catalog.projects.is_empty() {
        return None;
    }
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
                    let catalog = parse_catalog(&json, source);
                    if !catalog.projects.is_empty() {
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
        assert_eq!(catalog.projects.len(), 11);
        assert!(catalog.projects.iter().all(Project::is_victory_family));
        assert!(catalog.projects.iter().any(|project| project.id == "victory-xmem"));
        assert!(catalog.error.is_empty());
    }

    #[test]
    fn nuked_is_not_defaulted_for_every_project() {
        let catalog = load_snapshot();
        let nuked = catalog.projects.iter().filter(|project| project.nuked).count();
        assert_eq!(nuked, 6);
        assert_eq!(
            catalog.projects.iter().filter(|project| project.status == "已下架").count(),
            6
        );
        let kelvaroq = catalog
            .projects
            .iter()
            .find(|project| project.id == "kelvaroq")
            .expect("kelvaroq in snapshot");
        assert_eq!(kelvaroq.status, "公开");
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
        let public = catalog.projects.iter().find(|p| p.id == "victory-public").unwrap();
        let gone = catalog.projects.iter().find(|p| p.id == "victory-gone").unwrap();
        let private = catalog.projects.iter().find(|p| p.id == "victory-private").unwrap();
        assert_eq!(public.status, "公开");
        assert_eq!(gone.status, "已下架");
        assert_eq!(private.status, "无公开仓库");
    }
}
