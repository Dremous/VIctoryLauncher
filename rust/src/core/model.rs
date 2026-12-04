use crate::core::adapters::Adapter;

#[derive(Clone, Debug, Default)]
pub struct Score {
    pub score: f64,
    pub reached_key: String,
    pub reached_label: String,
    pub playable: bool,
}

#[derive(Clone, Debug, Default)]
pub struct Project {
    pub id: String,
    pub name: String,
    pub repo: String,
    pub summary: String,
    pub approach: String,
    pub target: String,
    pub tier: String,
    pub gpu: Vec<String>,
    pub highlights: Vec<String>,
    pub blockers: Vec<String>,
    pub based_on: Vec<String>,
    pub nuked: bool,
    pub archived: bool,
    pub missing: bool,
    pub has_public_repo: bool,
    pub stars: i64,
    pub missing_status: i64,
    pub status: String,
    pub status_detail: String,
    pub proof_label: String,
    pub proof_url: String,
    pub assessed_at: String,
    pub verification: String,
    pub fps: f64,
    pub story: f64,
    pub render: f64,
    pub stability: f64,
    pub score: Score,
    pub adapter: Adapter,
    pub source_only: bool,
}

impl Project {
    pub fn is_victory_family(&self) -> bool {
        crate::core::adapters::is_victory_family(&self.id, &self.based_on)
            || self.name.to_ascii_lowercase().contains("victory")
    }

    pub fn repo_url(&self) -> Option<String> {
        if self.repo.trim().is_empty() {
            None
        } else if self.repo.starts_with("http") {
            Some(self.repo.clone())
        } else {
            Some(format!("https://github.com/{}", self.repo))
        }
    }

    pub fn status_short(&self) -> &'static str {
        if self.nuked {
            "已下架"
        } else if self.missing {
            "仓库不可用"
        } else if self.archived {
            "已归档"
        } else if !self.has_public_repo {
            "无公开仓库"
        } else {
            "公开"
        }
    }
}

#[derive(Clone, Debug, Default)]
pub struct Catalog {
    pub updated: String,
    pub source: String,
    pub error: String,
    pub from_cache: bool,
    pub from_snapshot: bool,
    pub projects: Vec<Project>,
}
