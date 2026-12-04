use crate::core::model::Score;

#[derive(Clone, Copy, Debug, Default)]
pub struct ScoreInput {
    pub loader: f64,
    pub shaders: f64,
    pub graphics: f64,
    pub proven: f64,
    pub loads: f64,
    pub boots: f64,
    pub menu: f64,
    pub world: f64,
    pub playable: f64,
    pub story: f64,
    pub render: f64,
    pub fps: f64,
    pub stability: f64,
    pub manual_score: Option<f64>,
}

fn clamp01(value: f64) -> f64 {
    if !value.is_finite() {
        0.0
    } else {
        value.clamp(0.0, 1.0)
    }
}

pub fn score(input: ScoreInput) -> Score {
    let groundwork = 0.20 * clamp01(input.loader)
        + 0.28 * clamp01(input.shaders)
        + 0.32 * clamp01(input.graphics)
        + 0.20 * clamp01(input.proven);

    let mut value = 10.0 * groundwork;
    let mut reached_key = "groundwork";
    let mut reached_label = "打基础";
    let mut previous_tick = value;

    let steps = [
        ("loads", "可启动", 10.0, input.loads),
        ("boots", "首帧", 20.0, input.boots),
        ("menu", "主菜单", 30.0, input.menu),
        ("world", "进入世界", 40.0, input.world),
        ("playable", "可游玩", 50.0, input.playable),
    ];

    for (key, label, tick, progress) in steps {
        let progress = clamp01(progress);
        if progress >= 1.0 {
            value = tick;
            previous_tick = value;
            reached_key = key;
            reached_label = label;
            continue;
        }
        if progress > 0.0 {
            value = value.max(previous_tick + progress * (tick - previous_tick));
        }
        break;
    }

    let story = clamp01(input.story);
    let render = clamp01(input.render);
    let perf = clamp01(input.fps / 30.0);
    let stability = clamp01(input.stability);
    let quality = 0.35 * story + 0.25 * render + 0.20 * perf + 0.20 * stability;

    if reached_key == "playable" {
        value = 50.0 + quality * 50.0;
        if quality >= 1.0 {
            reached_key = "complete";
            reached_label = "完整通关";
        }
    }

    if let Some(manual) = input.manual_score {
        if manual.is_finite() {
            value = manual.clamp(0.0, 100.0);
        }
    }

    Score {
        score: (value * 10.0).round() / 10.0,
        reached_key: reached_key.to_owned(),
        reached_label: reached_label.to_owned(),
        playable: reached_key == "playable" || reached_key == "complete",
    }
}

pub fn band(score: f64) -> &'static str {
    if score >= 50.0 {
        "可游玩"
    } else if score >= 40.0 {
        "进入世界"
    } else if score >= 30.0 {
        "主菜单"
    } else if score >= 20.0 {
        "首帧"
    } else if score >= 10.0 {
        "可启动"
    } else {
        "打基础"
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn empty_project_has_no_score() {
        let result = score(ScoreInput::default());
        assert_eq!(result.score, 0.0);
        assert_eq!(result.reached_label, "打基础");
        assert!(!result.playable);
    }

    #[test]
    fn playable_project_crosses_fifty() {
        let result = score(ScoreInput {
            loader: 1.0,
            shaders: 0.5,
            graphics: 0.5,
            proven: 1.0,
            loads: 1.0,
            boots: 1.0,
            menu: 1.0,
            world: 1.0,
            playable: 1.0,
            story: 0.25,
            render: 0.25,
            fps: 10.0,
            stability: 0.8,
            manual_score: None,
        });
        assert!(result.playable);
        assert!(result.score > 50.0);
        assert!(result.score < 60.0);
    }

    #[test]
    fn manual_score_wins() {
        let result = score(ScoreInput {
            manual_score: Some(73.4),
            ..ScoreInput::default()
        });
        assert_eq!(result.score, 73.4);
    }
}
