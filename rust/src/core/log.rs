use std::fs::{self, OpenOptions};
use std::io::{Read, Seek, SeekFrom, Write};
use std::path::{Path, PathBuf};

use chrono::Local;

pub fn now_stamp() -> String {
    Local::now().format("%Y-%m-%d %H:%M:%S").to_string()
}

pub fn append(path: &Path, level: &str, message: &str) {
    if let Some(parent) = path.parent() {
        let _ = fs::create_dir_all(parent);
    }
    let _ = rotate_if_needed(path);
    if let Ok(mut file) = OpenOptions::new().create(true).append(true).open(path) {
        let _ = writeln!(file, "{} [{}] {}", now_stamp(), level, message);
    }
}

fn rotate_if_needed(path: &Path) -> std::io::Result<()> {
    let size = fs::metadata(path).map(|meta| meta.len()).unwrap_or(0);
    if size > 2 * 1024 * 1024 {
        let backup = path.with_extension("log.1");
        let _ = fs::remove_file(&backup);
        let _ = fs::rename(path, backup);
    }
    Ok(())
}

pub fn info(message: &str) {
    append(&default_log_path(), "INFO", message);
}

pub fn warn(message: &str) {
    append(&default_log_path(), "WARN", message);
}

pub fn error(message: &str) {
    append(&default_log_path(), "ERROR", message);
}

fn default_log_path() -> PathBuf {
    let base = std::env::current_exe()
        .ok()
        .and_then(|path| path.parent().map(Path::to_path_buf))
        .unwrap_or_else(|| PathBuf::from("."));
    base.join("VictoryLauncher.runtime")
        .join("log")
        .join("launcher.log")
}

pub fn read_tail(path: &Path, max_bytes: usize) -> String {
    let mut file = match fs::File::open(path) {
        Ok(file) => file,
        Err(error) => return format!("无法打开日志：{error}"),
    };
    let length = file.metadata().map(|meta| meta.len()).unwrap_or(0);
    let start = length.saturating_sub(max_bytes as u64);
    let _ = file.seek(SeekFrom::Start(start));
    let mut bytes = Vec::new();
    let _ = file.read_to_end(&mut bytes);
    String::from_utf8_lossy(&bytes).to_string()
}

fn crash_log_path() -> PathBuf {
    default_log_path().with_file_name("crash.log")
}

fn write_crash(level: &str, text: &str) {
    append(&crash_log_path(), level, text);
    append(&default_log_path(), level, text);
}

pub fn install_crash_handlers() {
    let previous = std::panic::take_hook();
    std::panic::set_hook(Box::new(move |info| {
        let payload = if let Some(message) = info.payload().downcast_ref::<&str>() {
            message.to_string()
        } else if let Some(message) = info.payload().downcast_ref::<String>() {
            message.clone()
        } else {
            "非字符串 panic".to_string()
        };
        let location = info
            .location()
            .map(|site| format!("{}:{}:{}", site.file(), site.line(), site.column()))
            .unwrap_or_else(|| "未知位置".to_string());
        let thread = std::thread::current()
            .name()
            .unwrap_or("未命名线程")
            .to_string();
        let backtrace = std::backtrace::Backtrace::force_capture();
        let text = format!(
            "Rust panic\n线程：{thread}\n位置：{location}\n信息：{payload}\n回溯：\n{backtrace}"
        );
        write_crash("PANIC", &text);
        previous(info);
    }));

    #[cfg(windows)]
    install_native_exception_handler();
}

#[cfg(windows)]
fn install_native_exception_handler() {
    use std::ffi::c_void;

    #[repr(C)]
    struct ExceptionRecord {
        code: u32,
        flags: u32,
        record: *mut ExceptionRecord,
        address: *mut c_void,
        parameter_count: u32,
        information: [usize; 15],
    }

    #[repr(C)]
    struct ExceptionPointers {
        exception_record: *mut ExceptionRecord,
        context_record: *mut c_void,
    }

    #[link(name = "kernel32")]
    extern "system" {
        fn SetUnhandledExceptionFilter(
            filter: Option<unsafe extern "system" fn(*mut c_void) -> i32>,
        ) -> *mut c_void;
    }

    unsafe extern "system" fn filter(pointers: *mut c_void) -> i32 {
        if !pointers.is_null() {
            let pointers = pointers as *mut ExceptionPointers;
            let record = unsafe { (*pointers).exception_record };
            if !record.is_null() {
                let (code, address, parameters) = unsafe {
                    (
                        (*record).code,
                        (*record).address as usize,
                        (*record).parameter_count.min(15),
                    )
                };
                let mut values = String::new();
                for index in 0..parameters as usize {
                    let value = unsafe { (*record).information[index] };
                    values.push_str(&format!("\n参数{index}：0x{value:016X}"));
                }
                write_crash(
                    "CRASH",
                    &format!(
                        "原生异常\n异常代码：0x{code:08X}\n异常地址：0x{address:016X}{values}\n请同时查看同目录的 launcher.log。"
                    ),
                );
            }
        }
        0
    }

    unsafe {
        SetUnhandledExceptionFilter(Some(filter));
    }
}
