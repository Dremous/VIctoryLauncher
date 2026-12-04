#[cfg(windows)]
use std::process::Command;

pub fn os_version() -> String {
    #[cfg(windows)]
    {
        if let Some(line) = run_powershell("(Get-CimInstance Win32_OperatingSystem).Caption") {
            return line;
        }
    }
    std::env::consts::OS.to_owned()
}

pub fn gpu_name() -> String {
    #[cfg(windows)]
    {
        if let Some(line) = run_powershell(
            "(Get-CimInstance Win32_VideoController | Select-Object -First 1 -ExpandProperty Name)",
        ) {
            return line;
        }
    }
    "未知".into()
}

pub fn memory_summary() -> String {
    #[cfg(windows)]
    {
        if let Some(line) = run_powershell(
            "$os=Get-CimInstance Win32_OperatingSystem; \
             '{0:N1} GB' -f ($os.TotalVisibleMemorySize/1MB)",
        ) {
            return line;
        }
    }
    "未知".into()
}

pub fn summary() -> String {
    format!(
        "OS：{}\r\nGPU：{}\r\n内存：{}\r\n架构：{}",
        os_version(),
        gpu_name(),
        memory_summary(),
        std::env::consts::ARCH
    )
}

#[cfg(windows)]
fn run_powershell(script: &str) -> Option<String> {
    use std::os::windows::process::CommandExt;
    let output = Command::new("powershell")
        .args([
            "-NoLogo",
            "-NoProfile",
            "-NonInteractive",
            "-ExecutionPolicy",
            "Bypass",
            "-Command",
            script,
        ])
        .creation_flags(0x0800_0000)
        .output()
        .ok()?;
    let text = String::from_utf8_lossy(&output.stdout).trim().to_owned();
    if text.is_empty() {
        None
    } else {
        Some(text.lines().next().unwrap_or_default().trim().to_owned())
    }
}
