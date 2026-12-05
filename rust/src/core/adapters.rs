#[derive(Clone, Debug, Default)]
pub struct Adapter {
    pub id: String,
    pub label: String,
    pub exe_names: Vec<String>,
    pub arguments_template: String,
    pub note: String,
    pub known: bool,
}

impl Adapter {
    pub fn custom() -> Self {
        Self {
            id: "custom".into(),
            label: "自定义命令".into(),
            exe_names: Vec::new(),
            arguments_template: String::new(),
            note: "该项目没有内置适配器。选择它自己的运行库后，在这里填写参数模板即可启动。".into(),
            known: false,
        }
    }
}

pub fn is_victory_family(project_id: &str, based_on: &[String]) -> bool {
    if based_on.iter().any(|value| {
        let name = value.to_ascii_lowercase();
        name == "marvis" || name == "victory-gta6" || name.contains("victory")
    }) {
        return true;
    }
    matches!(project_id, "marvis" | "victory-gta6" | "victory-nvidia")
}

pub fn adapter_for(project_id: &str, based_on: &[String]) -> Adapter {
    match project_id {
        "darner" => Adapter {
            id: "darner".into(),
            label: "Darner 独立运行时".into(),
            exe_names: vec!["darner.exe".into(), "victory.exe".into()],
            arguments_template: String::new(),
            note: "Darner 发布提供的是 darner.exe，直接启动即可；启动器会把 DARNER_GAME_DIR 指向共用的 games 目录。".into(),
            known: true,
        },
        "victory-xmem" => Adapter {
            id: "victory".into(),
            label: "VIctory XMEM 每日构建".into(),
            exe_names: vec!["victory.exe".into()],
            arguments_template: "run \"{gameExe}\" --execute --console series-x".into(),
            note: "从 Dremous/VIctory-xmem-build 的 nightly 下载 victory.exe；上游仅支持 Linux + AMD（RADV），Windows 目标需在 Wine 中运行，直接命令是 run <游戏 exe> --execute。".into(),
            known: true,
        },
        _ if is_victory_family(project_id, based_on) => Adapter {
            id: "victory".into(),
            label: "VIctory 兼容运行时".into(),
            exe_names: vec!["victory.exe".into()],
            arguments_template: "play \"{gameExe}\"".into(),
            note: "只使用通用的 play 命令，不注入任何 VIctory-NVIDIA 专属画面或 F1 参数。".into(),
            known: true,
        },
        _ => Adapter::custom(),
    }
}

pub fn expand_arguments(
    template: &str,
    game_dir: &str,
    game_exe: &str,
    game_name: &str,
    project_id: &str,
    project_name: &str,
) -> String {
    template
        .replace("{gameDir}", game_dir)
        .replace("{gameExe}", game_exe)
        .replace("{gameName}", game_name)
        .replace("{projectId}", project_id)
        .replace("{projectName}", project_name)
        .trim()
        .to_owned()
}

pub fn split_windows_args(text: &str) -> Vec<String> {
    let mut args = Vec::new();
    let mut current = String::new();
    let mut in_quotes = false;
    let mut token_started = false;

    for ch in text.chars() {
        match ch {
            '"' => {
                in_quotes = !in_quotes;
                token_started = true;
            }
            c if c.is_whitespace() && !in_quotes => {
                if token_started {
                    args.push(std::mem::take(&mut current));
                    token_started = false;
                }
            }
            c => {
                current.push(c);
                token_started = true;
            }
        }
    }
    if token_started {
        args.push(current);
    }
    args
}

pub fn quote_argument(value: &str) -> String {
    if value.is_empty() {
        return "\"\"".into();
    }
    if !value.chars().any(|c| c.is_whitespace() || c == '"') {
        return value.into();
    }
    let mut quoted = String::from("\"");
    let mut backslashes = 0;
    for ch in value.chars() {
        match ch {
            '\\' => backslashes += 1,
            '"' => {
                quoted.push_str(&"\\".repeat(backslashes * 2 + 1));
                quoted.push('"');
                backslashes = 0;
            }
            _ => {
                quoted.push_str(&"\\".repeat(backslashes));
                quoted.push(ch);
                backslashes = 0;
            }
        }
    }
    quoted.push_str(&"\\".repeat(backslashes * 2));
    quoted.push('"');
    quoted
}

pub fn command_preview(exe: &str, args: &[String]) -> String {
    let mut line = quote_argument(exe);
    for arg in args {
        line.push(' ');
        line.push_str(&quote_argument(arg));
    }
    line
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn known_adapters() {
        let adapter = adapter_for("victory-nvidia", &[]);
        assert!(adapter.known);
        assert_eq!(adapter.arguments_template, "play \"{gameExe}\"");

        let adapter = adapter_for("victory-xmem", &[]);
        assert_eq!(
            adapter.arguments_template,
            "run \"{gameExe}\" --execute --console series-x"
        );

        let adapter = adapter_for("darner", &[]);
        assert!(adapter.known);
        assert_eq!(adapter.exe_names[0], "darner.exe");
        assert!(adapter.arguments_template.is_empty());

        let adapter = adapter_for("whatever", &["marvis".into()]);
        assert_eq!(adapter.id, "victory");
        assert_eq!(adapter.arguments_template, "play \"{gameExe}\"");
    }

    #[test]
    fn only_victory_roots_and_branches_are_known() {
        assert!(is_victory_family("victory-nvidia", &[]));
        assert!(is_victory_family("branch", &["marvis".into()]));
        assert!(!is_victory_family("dexnom", &[]));
        assert!(!is_victory_family("zettrox", &[]));
        assert!(!is_victory_family("vitoriabr", &[]));
        assert!(!is_victory_family("unrelated", &["xcl".into()]));
    }

    #[test]
    fn custom_adapter_is_empty() {
        let adapter = adapter_for("unknown", &[]);
        assert!(!adapter.known);
        assert!(adapter.arguments_template.is_empty());
    }

    #[test]
    fn splits_quoted_arguments() {
        let args = split_windows_args("play \"C:\\Games\\GTA VI\" --flag");
        assert_eq!(args, vec!["play", "C:\\Games\\GTA VI", "--flag"]);
    }

    #[test]
    fn expands_placeholders() {
        let args = expand_arguments(
            "play \"{gameExe}\" {projectId}",
            "C:\\Game",
            "C:\\Game\\game.exe",
            "game.exe",
            "kelvaroq",
            "Kelvaroq",
        );
        assert_eq!(args, "play \"C:\\Game\\game.exe\" kelvaroq");
    }

    #[test]
    fn quotes_spaces_and_quotes() {
        assert_eq!(quote_argument("plain"), "plain");
        assert_eq!(quote_argument("C:\\GTA VI"), "\"C:\\GTA VI\"");
        assert_eq!(quote_argument("a\"b"), "\"a\\\"b\"");
    }
}
