use std::cell::{Cell, RefCell};
use std::collections::HashMap;
use std::ffi::c_void;
use std::path::{Path, PathBuf};
use std::sync::mpsc::{self, Receiver, Sender};
use std::thread;
use std::time::Instant;

use windows::core::PCWSTR;
use windows::Win32::Foundation::{
    COLORREF, HINSTANCE, HWND, LPARAM, LRESULT, POINT, RECT, WPARAM,
};
use windows::Win32::Graphics::Gdi::{
    BeginPaint, BitBlt, CreateCompatibleBitmap, CreateCompatibleDC, CreateFontW, CreatePen,
    CreateSolidBrush, DeleteDC, DeleteObject, Ellipse, EndPaint, FillRect, GetDC, GetTextExtentPoint32W,
    HBRUSH, HBITMAP, HDC, HFONT, HGDIOBJ, HPEN, InvalidateRect, LineTo, MoveToEx, RedrawWindow,
    ReleaseDC, SelectObject, SetBkColor, SetBkMode, SetTextColor, TextOutW, UpdateWindow, OPAQUE,
    PAINTSTRUCT, PS_SOLID, REDRAW_WINDOW_FLAGS, RoundRect, SRCCOPY, TRANSPARENT,
};
use windows::Win32::System::LibraryLoader::GetModuleHandleW;
use windows::Win32::UI::Controls::DRAWITEMSTRUCT;
use windows::Win32::UI::HiDpi::{
    DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2, GetDpiForSystem, SetProcessDpiAwarenessContext,
};
use windows::Win32::UI::Shell::ShellExecuteW;
use windows::Win32::UI::WindowsAndMessaging::{
    CreateWindowExW, DefWindowProcW, DestroyWindow, DispatchMessageW,
    GetClassNameW, GetClientRect, GetCursorPos, GetDlgCtrlID, GetDlgItem, GetMessageW,
    GetParent, GetSystemMetrics, GetWindowRect, IsChild, IsZoomed, KillTimer, MessageBoxW, PostMessageW,
    PostQuitMessage, RegisterClassExW, SendMessageW, SetForegroundWindow, SetTimer, ShowWindow, TranslateMessage, WindowFromPoint, HMENU, MB_ICONERROR,
    MB_ICONINFORMATION, MB_OK, MESSAGEBOX_STYLE, MSG, SW_MAXIMIZE, SW_MINIMIZE, SW_RESTORE, SW_SHOW, SW_SHOWNORMAL, SM_CXSCREEN,
    SM_CYSCREEN, WINDOW_EX_STYLE, WINDOW_STYLE, WNDCLASSEXW, WNDCLASS_STYLES,
};

#[link(name = "uxtheme")]
extern "system" {
    fn SetWindowTheme(hwnd: HWND, sub_app: PCWSTR, sub_id: PCWSTR) -> i32;
}

#[link(name = "dwmapi")]
extern "system" {
    fn DwmSetWindowAttribute(
        hwnd: *mut c_void,
        attribute: u32,
        value: *const c_void,
        size: u32,
    ) -> i32;
}

use crate::core::diagnostics;
use crate::core::launch;
use crate::core::log;
use crate::core::model::{Catalog, Project};
use crate::core::paths::Paths;
use crate::core::portwatch;
use crate::core::runtime::{self, ProjectCheck, RuntimeBuild};
use crate::core::state::State;
use crate::core::update::{self, UpdateInfo};
use crate::core::APP_VERSION;
use crate::ui::widgets::{self, *};

const WM_APP_CATALOG: u32 = 0x8000 + 1;
const WM_APP_CLOSE: u32 = 0x8000 + 4;
const WM_APP_REPAINT: u32 = 0x8000 + 3;
const WM_APP_UPDATE: u32 = 0x8000 + 2;
const WM_CREATE_MSG: u32 = 0x0001;
#[link(name = "user32")]
extern "system" {
    fn ShowScrollBar(hwnd: HWND, wbar: i32, bshow: i32) -> i32;
    fn EnableWindow(hwnd: HWND, enable: i32) -> i32;
    fn ReleaseCapture() -> i32;
    fn ScreenToClient(hwnd: HWND, point: *mut POINT) -> i32;
    fn SetWindowPos(hwnd: HWND, after: HWND, x: i32, y: i32, cx: i32, cy: i32, flags: u32) -> i32;
    fn SetFocus(hwnd: HWND) -> HWND;
    fn SystemParametersInfoW(action: u32, param: u32, pv: *mut c_void, winini: u32) -> i32;
}

#[link(name = "comctl32")]
extern "system" {
    fn SetWindowSubclass(
        hwnd: HWND,
        subclass: Option<
            unsafe extern "system" fn(HWND, u32, WPARAM, LPARAM, usize, usize) -> LRESULT,
        >,
        id: usize,
        data: usize,
    ) -> i32;
    fn DefSubclassProc(hwnd: HWND, message: u32, wparam: WPARAM, lparam: LPARAM) -> LRESULT;
}

const WM_PAINT_MSG: u32 = 0x000F;
const WM_ERASEBKGND_MSG: u32 = 0x0014;
const WM_DRAWITEM_MSG: u32 = 0x002B;
const WM_COMMAND_MSG: u32 = 0x0111;
const WM_CTLCOLORSTATIC_MSG: u32 = 0x0138;
const WM_CTLCOLOREDIT_MSG: u32 = 0x0133;
const WM_CTLCOLORLISTBOX_MSG: u32 = 0x0134;
const WM_CTLCOLORBTN_MSG: u32 = 0x0135;
const WM_MOUSEWHEEL_MSG: u32 = 0x020A;
const LB_GETCOUNT_MSG: u32 = 0x018B;
const LB_GETTOPINDEX_MSG: u32 = 0x018E;
const LB_SETTOPINDEX_MSG: u32 = 0x0197;
const EM_LINESCROLL_MSG: u32 = 0x00B6;
const WM_CLOSE_MSG: u32 = 0x0010;
const WM_DESTROY_MSG: u32 = 0x0002;

const COLOR_BG: u32 = 0x00E8F1E2;
const COLOR_CARD: u32 = 0x00F4F9EC;
const COLOR_HEADER: u32 = 0x00384B39;
const COLOR_ACCENT: u32 = 0x006B8F66;
const COLOR_ACCENT_DARK: u32 = 0x004D6B4B;
const COLOR_ACCENT_SOFT: u32 = 0x00E7F2E1;
const COLOR_ACCENT_LIGHT: u32 = 0x00B8D9A7;
const COLOR_TEXT: u32 = 0x002E3A30;
const COLOR_MUTED: u32 = 0x006A766B;
const COLOR_BORDER: u32 = 0x00D2DFCF;
const COLOR_FIELD_BORDER: u32 = 0x00C2D3BC;
const COLOR_FIELD: u32 = 0x00E3F0D8;
const COLOR_SHADOW: u32 = 0x00DAE6D5;
const COLOR_SHADOW_DEEP: u32 = 0x00D2E0CC;
const COLOR_ROW_ALT: u32 = 0x00EDF5E1;
const COLOR_LIGHT: u32 = 0x00F7FAF2;
const COLOR_NAV_IDLE: u32 = 0x00C6D6C5;
const COLOR_NAV_ACTIVE: u32 = 0x00D9E8D3;
const COLOR_CHIP: u32 = 0x00465E4C;
const COLOR_CHIP_BORDER: u32 = 0x005B735F;
const COLOR_BUTTON_HOVER: u32 = 0x00EAF2E0;
const COLOR_PRIMARY_SOFT: u32 = 0x00D9E9D3;
const COLOR_PRIMARY_HOVER: u32 = 0x00CDE2C7;
const COLOR_PRIMARY_PRESS: u32 = 0x00BED8B8;
const COLOR_PRIMARY_BORDER: u32 = 0x00B7D1AF;
const COLOR_ROW_HOVER: u32 = 0x00EDF5E9;
const COLOR_WARN: u32 = 0x004E91D9;
const TIMER_MOTION: usize = 1;
const NAV_START: i32 = 310;
const NAV_BUTTON_WIDTH: i32 = 118;
const NAV_PILL_INSET: i32 = 7;
const NAV_PILL_WIDTH: i32 = 104;

const ID_NAV_BASE: u16 = 100;
const ID_TEMPLATE_EDIT: u16 = 306;
const ID_TEMPLATE_RESET: u16 = 307;
const ID_EXTRA_ARGS_EDIT: u16 = 308;
const ID_PREVIEW_EDIT: u16 = 312;
const ID_LAUNCH_BUTTON: u16 = 313;
const ID_SAVE_BUTTON: u16 = 314;
const ID_CHECK_BUTTON: u16 = 315;
const ID_OPEN_DATA_BUTTON: u16 = 316;
const ID_LAUNCH_STATUS: u16 = 317;
const ID_RUNTIME_DOWNLOAD: u16 = 318;
const ID_LAUNCH_PROJECT: u16 = 305;
const ID_LAUNCH_PROJECT_LIST: u16 = 304;

const ID_PROJECT_SEARCH: u16 = 400;
const ID_PROJECT_FILTER: u16 = 401;
const ID_PROJECT_FILTER_ALL: u16 = 410;
const ID_PROJECT_FILTER_PLAYABLE: u16 = 411;
const ID_PROJECT_FILTER_PUBLIC: u16 = 412;
const ID_PROJECT_FILTER_DELISTED: u16 = 413;
const PROJECT_FILTER_IDS: [u16; 4] = [
    ID_PROJECT_FILTER_ALL,
    ID_PROJECT_FILTER_PLAYABLE,
    ID_PROJECT_FILTER_PUBLIC,
    ID_PROJECT_FILTER_DELISTED,
];
const PROJECT_FILTER_LABELS: [&str; 4] = ["全部", "可玩", "公开", "下架"];
const ID_PROJECT_REFRESH: u16 = 402;
const ID_PROJECT_STATS: u16 = 403;
const ID_PROJECT_LIST: u16 = 404;
const ID_PROJECT_REPO: u16 = 406;
const ID_PROJECT_PROOF: u16 = 407;
const ID_PROJECT_DETAIL: u16 = 408;
const ID_PROJECT_STATUS: u16 = 409;
const ID_PROJECT_DOWNLOAD: u16 = 420;
const ID_PROJECT_CHECK: u16 = 421;

const ID_UPDATE_CHECK: u16 = 500;
const ID_UPDATE_INSTALL: u16 = 501;
const ID_UPDATE_RELEASES: u16 = 502;
const ID_UPDATE_NOTES: u16 = 503;
const ID_UPDATE_STATUS: u16 = 504;

const ID_DIAG_GENERATE: u16 = 600;
const ID_DIAG_EXPORT: u16 = 601;
const ID_DIAG_DATA: u16 = 602;
const ID_DIAG_LOG: u16 = 603;
const ID_DIAG_REPORT: u16 = 604;
const ID_DIAG_STATUS: u16 = 605;

const ID_LOGS_COMBO: u16 = 700;
const ID_LOGS_REFRESH: u16 = 701;
const ID_LOGS_OPEN: u16 = 702;
const ID_LOGS_TEXT: u16 = 703;
const ID_LOGS_STATUS: u16 = 704;

const ID_SET_DATA: u16 = 807;
const ID_SET_ABOUT: u16 = 808;
const ID_SET_RUNTIME: u16 = 811;
const ID_SET_GAME: u16 = 812;
const ID_SET_DOWNLOAD: u16 = 813;
const ID_SET_STATUS: u16 = 814;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Page {
    Launch,
    Projects,
    Update,
    Diagnostics,
    Logs,
    Settings,
}

impl Page {
    fn from_index(index: u16) -> Self {
        match index {
            0 => Page::Launch,
            1 => Page::Projects,
            2 => Page::Update,
            3 => Page::Diagnostics,
            4 => Page::Logs,
            _ => Page::Settings,
        }
    }

    fn index(self) -> u16 {
        match self {
            Page::Launch => 0,
            Page::Projects => 1,
            Page::Update => 2,
            Page::Diagnostics => 3,
            Page::Logs => 4,
            Page::Settings => 5,
        }
    }
}

const NAV_LABELS: [&str; 6] = ["启动", "项目", "更新", "诊断", "日志", "设置"];

#[derive(Clone, Debug)]
enum UpdateUi {
    Idle,
    Checking,
    Latest,
    Available(UpdateInfo),
    Downloading,
    Failed(String),
}

impl Default for UpdateUi {
    fn default() -> Self {
        UpdateUi::Idle
    }
}

#[derive(Debug)]
enum UpdateEvent {
    Checked(Result<Option<UpdateInfo>, String>),
    Installed(Result<(), String>),
    Runtime(Result<RuntimeBuild, String>),
    ProjectBuild(Result<RuntimeBuild, String>),
    ProjectCheck(Result<ProjectCheck, String>),
    DownloadProgress { downloaded: u64, total: u64 },
}

#[derive(Clone, Copy, PartialEq, Eq)]
enum ProjectTask {
    Download,
    Check,
}

#[derive(Clone, Copy)]
struct NavPaint {
    page: usize,
    bold: isize,
    header: isize,
    light: u32,
    muted: u32,
}

#[derive(Clone, Copy)]
struct MotionPaint {
    nav_left: i32,
    nav_width: i32,
    page_reveal: f32,
    hover_id: u16,
    hover_amount: f32,
    hover_old_id: u16,
    hover_old_amount: f32,
    row_hover: i32,
    row_hover_amount: f32,
}

impl MotionPaint {
    const fn initial(nav_left: i32, nav_width: i32) -> Self {
        Self {
            nav_left,
            nav_width,
            page_reveal: 1.0,
            hover_id: 0,
            hover_amount: 0.0,
            hover_old_id: 0,
            hover_old_amount: 0.0,
            row_hover: -1,
            row_hover_amount: 0.0,
        }
    }
}

#[derive(Clone, Copy)]
struct ThemePaint {
    bg: isize,
    card: isize,
    field: isize,
    border: u32,
    text: u32,
}

struct Fonts {
    ui: HFONT,
    bold: HFONT,
    title: HFONT,
    mono: HFONT,
}

impl Fonts {
    unsafe fn new(scale: f32) -> Self {
        let face = wide("Microsoft YaHei UI");
        let mono_face = wide("Consolas");
        let h = |size: i32| -((size as f32 * scale).round() as i32);
        Self {
            ui: CreateFontW(h(16), 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 5, 0, PCWSTR(face.as_ptr())),
            bold: CreateFontW(h(17), 0, 0, 0, 600, 0, 0, 0, 1, 0, 0, 5, 0, PCWSTR(face.as_ptr())),
            title: CreateFontW(h(23), 0, 0, 0, 600, 0, 0, 0, 1, 0, 0, 5, 0, PCWSTR(face.as_ptr())),
            mono: CreateFontW(h(15), 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 5, 0, PCWSTR(mono_face.as_ptr())),
        }
    }
}

fn wide(text: &str) -> Vec<u16> {
    let mut wide: Vec<u16> = text.encode_utf16().collect();
    wide.push(0);
    wide
}

fn null_hwnd() -> HWND {
    HWND(std::ptr::null_mut())
}

fn initial_scale() -> f32 {
    if let Ok(value) = std::env::var("VIPORT_UI_SCALE") {
        if let Ok(scale) = value.trim().parse::<f32>() {
            return scale.clamp(0.8, 4.0);
        }
    }
    unsafe {
        let dpi = GetDpiForSystem();
        let mut scale = if dpi >= 72 { dpi as f32 / 96.0 } else { 1.0 };
        let screen_width = GetSystemMetrics(SM_CXSCREEN) as f32;
        let screen_height = GetSystemMetrics(SM_CYSCREEN) as f32;
        if screen_width > 0.0 {
            scale = scale.min(screen_width / 1240.0);
        }
        if screen_height > 0.0 {
            scale = scale.min(screen_height / 900.0);
        }
        scale.clamp(0.8, 4.0)
    }
}

pub struct App {
    hwnd: HWND,
    instance: HINSTANCE,
    paths: Paths,
    state: State,
    catalog: Catalog,
    project: Project,
    project_preview: Option<Project>,
    launch_projects: Vec<Project>,
    project_menu_open: bool,
    page: Page,
    page_ready: bool,
    motion: MotionPaint,
    nav_animating: bool,
    nav_from: i32,
    nav_to: i32,
    nav_started: Instant,
    page_reveal_started: Instant,
    page_reveal_active: bool,
    hover_target: u16,
    caption_hover: u8,
    window_max: bool,
    restore_rect: RECT,
    hover_previous: u16,
    hover_started: Instant,
    row_hover_target: i32,
    row_hover_previous: i32,
    row_hover_started: Instant,
    timer_on: bool,
    timer_fast: bool,
    controls: Vec<HWND>,
    field_rects: Vec<(u16, i32, i32, i32, i32)>,
    focused_field: Option<u16>,
    fonts: Fonts,
    bg_brush: HBRUSH,
    card_brush: HBRUSH,
    header_brush: HBRUSH,
    accent_brush: HBRUSH,
    field_brush: HBRUSH,
    border_brush: HBRUSH,
    shadow_brush: HBRUSH,
    accent_soft_brush: HBRUSH,
    row_alt_brush: HBRUSH,
    warn_brush: HBRUSH,
    catalog_tx: Sender<Catalog>,
    catalog_rx: Receiver<Catalog>,
    catalog_running: bool,
    update_tx: Sender<UpdateEvent>,
    update_rx: Receiver<UpdateEvent>,
    update_ui: UpdateUi,
    runtime_downloading: bool,
    project_task: Option<ProjectTask>,
    logs: Vec<PathBuf>,
    search: String,
    filter: usize,
    status: String,
    catalog_error: String,
}

impl App {
    unsafe fn new(hwnd: HWND) -> Self {
        let paths = Paths::new();
        paths.ensure();
        let mut state = State::load(&paths.state_file());
        let catalog = portwatch::load_cache(&paths.cache_file())
            .unwrap_or_else(portwatch::load_snapshot);
        let project = resolve_project(&catalog, &state, &paths);
        if state.project_id.trim().is_empty() {
            state.project_id = project.id.clone();
        }
        if state.arguments_template.trim().is_empty() {
            state.arguments_template = project.adapter.arguments_template.clone();
        } else if (project.id == runtime::XMEM_PROJECT_ID || project.id == "darner")
            && matches!(
                state.arguments_template.trim(),
                "play \"{gameExe}\"" | "play \"{gameDir}\""
            )
        {
            state.arguments_template = project.adapter.arguments_template.clone();
        }
        let (catalog_tx, catalog_rx) = mpsc::channel();
        let (update_tx, update_rx) = mpsc::channel();
        let instance = GetModuleHandleW(PCWSTR(std::ptr::null()))
            .map(|module| HINSTANCE(module.0))
            .unwrap_or(HINSTANCE(std::ptr::null_mut()));
        let fonts = Fonts::new(widgets::scale());
        let bg_brush = CreateSolidBrush(COLORREF(COLOR_BG));
        let card_brush = CreateSolidBrush(COLORREF(COLOR_CARD));
        let header_brush = CreateSolidBrush(COLORREF(COLOR_HEADER));
        let accent_brush = CreateSolidBrush(COLORREF(COLOR_ACCENT));
        let field_brush = CreateSolidBrush(COLORREF(COLOR_FIELD));
        let border_brush = CreateSolidBrush(COLORREF(COLOR_BORDER));
        let shadow_brush = CreateSolidBrush(COLORREF(COLOR_SHADOW));
        let accent_soft_brush = CreateSolidBrush(COLORREF(COLOR_ACCENT_SOFT));
        let row_alt_brush = CreateSolidBrush(COLORREF(COLOR_ROW_ALT));
        let warn_brush = CreateSolidBrush(COLORREF(COLOR_WARN));
        let catalog_error = catalog.error.clone();
        let page = Page::Launch;
        let nav_left = nav_pill_left(page.index() as usize);
        let motion = MotionPaint::initial(nav_left, widgets::px(NAV_PILL_WIDTH));
        MOTION_PAINT.with(|slot| slot.set(motion));
        THEME_PAINT.with(|slot| slot.set(Some(ThemePaint {
            bg: bg_brush.0 as isize,
            card: card_brush.0 as isize,
            field: field_brush.0 as isize,
            border: COLOR_BORDER,
            text: COLOR_TEXT,
        })));
        NAV_PAINT.with(|slot| slot.set(Some(NavPaint {
            page: page.index() as usize,
            bold: fonts.bold.0 as isize,
            header: header_brush.0 as isize,
            light: COLOR_LIGHT,
            muted: COLOR_NAV_IDLE,
        })));

        Self {
            hwnd,
            instance,
            paths,
            state,
            catalog,
            project,
            project_preview: None,
            launch_projects: Vec::new(),
            project_menu_open: false,
            page,
            page_ready: false,
            motion,
            nav_animating: false,
            nav_from: nav_left,
            nav_to: nav_left,
            nav_started: Instant::now(),
            page_reveal_started: Instant::now(),
            page_reveal_active: false,
            hover_target: 0,
            caption_hover: 0,
            window_max: false,
            restore_rect: RECT::default(),
            hover_previous: 0,
            hover_started: Instant::now(),
            row_hover_target: -1,
            row_hover_previous: -1,
            row_hover_started: Instant::now(),
            timer_on: false,
            timer_fast: false,
            controls: Vec::new(),
            field_rects: Vec::new(),
            focused_field: None,
            fonts,
            bg_brush,
            card_brush,
            header_brush,
            accent_brush,
            field_brush,
            border_brush,
            shadow_brush,
            accent_soft_brush,
            row_alt_brush,
            warn_brush,
            catalog_tx,
            catalog_rx,
            catalog_running: false,
            update_tx,
            update_rx,
            update_ui: UpdateUi::Idle,
            runtime_downloading: false,
            project_task: None,
            logs: Vec::new(),
            search: String::new(),
            filter: 0,
            status: String::from("就绪"),
            catalog_error,
        }
    }

    fn add(&mut self, hwnd: HWND) {
        if !hwnd.0.is_null() {
            self.controls.push(hwnd);
        }
    }

    fn publish_motion(&self) {
        MOTION_PAINT.with(|slot| slot.set(self.motion));
    }

    fn start_motion_timer(&mut self) {
        if self.timer_on {
            return;
        }
        let interval = if self.timer_fast { 16 } else { 80 };
        unsafe {
            SetTimer(self.hwnd, TIMER_MOTION, interval, None);
        }
        self.timer_on = true;
    }

    fn set_motion_fast(&mut self, fast: bool) {
        if self.timer_fast == fast {
            return;
        }
        self.timer_fast = fast;
        if self.timer_on {
            unsafe {
                SetTimer(self.hwnd, TIMER_MOTION, if fast { 16 } else { 80 }, None);
            }
        }
    }

    fn stop_motion_timer(&mut self) {
        if !self.timer_on {
            return;
        }
        unsafe {
            KillTimer(self.hwnd, TIMER_MOTION);
        }
        self.timer_on = false;
    }

    fn start_nav_animation(&mut self, from: usize, to: usize) {
        let from_left = self.motion.nav_left;
        let to_left = nav_pill_left(to);
        if from == to {
            self.motion.nav_left = to_left;
            self.nav_from = to_left;
            self.nav_to = to_left;
            self.nav_animating = false;
        } else {
            self.nav_from = from_left;
            self.nav_to = to_left;
            self.nav_started = Instant::now();
            self.nav_animating = true;
            let _ = from;
        }
        self.publish_motion();
    }

    fn start_page_reveal(&mut self) {
        self.motion.page_reveal = 0.0;
        self.page_reveal_started = Instant::now();
        self.page_reveal_active = true;
    }

    fn invalidate_button(&self, id: u16) {
        if id == 0 {
            return;
        }
        unsafe {
            if let Ok(hwnd) = GetDlgItem(self.hwnd, id as i32) {
                let _ = InvalidateRect(hwnd, None, false);
            }
        }
    }

    fn invalidate_nav(&self) {
        unsafe {
            if let Ok(hwnd) = GetDlgItem(self.hwnd, ID_NAV_BASE as i32) {
                let _ = InvalidateRect(hwnd, None, false);
            }
        }
    }

    fn repaint_nav(&self) {
        unsafe {
            if let Ok(hwnd) = GetDlgItem(self.hwnd, ID_NAV_BASE as i32) {
                let _ = RedrawWindow(
                    hwnd,
                    None,
                    None,
                    REDRAW_WINDOW_FLAGS(0x0001 | 0x0020 | 0x0100),
                );
            }
        }
    }

    fn hit_test_hover(&self) -> (u16, i32) {
        unsafe {
            let mut point = POINT::default();
            if GetCursorPos(&mut point).is_err() {
                return (0, -1);
            }
            let hit = WindowFromPoint(point);
            if hit.0.is_null() || !IsChild(self.hwnd, hit).as_bool() {
                return (0, -1);
            }
            let mut class_buffer = [0u16; 64];
            let class_len = GetClassNameW(hit, &mut class_buffer);
            let class = &class_buffer[..(class_len.max(0) as usize).min(class_buffer.len())];
            let id = GetDlgCtrlID(hit).max(0) as u16;
            if class_name_is(class, "Button") {
                if id == ID_NAV_BASE {
                    let mut rect = RECT::default();
                    let _ = GetWindowRect(hit, &mut rect);
                    let local_x = (point.x - rect.left).max(0);
                    let index = (local_x / widgets::px(NAV_BUTTON_WIDTH))
                        .clamp(0, NAV_LABELS.len() as i32 - 1) as u16;
                    return (ID_NAV_BASE + index, -1);
                }
                return (id, -1);
            }
            if class_name_is(class, "ListBox") && id == ID_PROJECT_LIST {
                let mut list_rect = RECT::default();
                let _ = GetWindowRect(hit, &mut list_rect);
                let local_x = point.x - list_rect.left;
                let local_y = point.y - list_rect.top;
                let packed = (local_y << 16) | (local_x as u16 as i32);
                let result = SendMessageW(hit, 0x01A9, WPARAM(0), LPARAM(packed as isize));
                let row = (result.0 & 0xFFFF) as i32;
                let inside = ((result.0 >> 16) & 0xFFFF) != 0;
                if inside {
                    return (0, row);
                }
            }
            (0, -1)
        }
    }

    fn tick_motion(&mut self) {
        let now = Instant::now();
        let mut parent_dirty = false;
        let mut nav_dirty = false;
        let mut button_dirty = 0u16;
        let mut old_button_dirty = 0u16;
        let mut list_dirty = false;

        let mut nav_finished = false;
        if self.nav_animating {
            let progress = (now.duration_since(self.nav_started).as_secs_f32() / 0.24).clamp(0.0, 1.0);
            let eased = ease_out_cubic(progress);
            self.motion.nav_left =
                (self.nav_from as f32 + (self.nav_to - self.nav_from) as f32 * eased).round() as i32;
            nav_dirty = true;
            if progress >= 1.0 {
                self.nav_animating = false;
                self.motion.nav_left = self.nav_to;
                nav_finished = true;
            }
        }

        if self.page_reveal_active {
            let progress = (now.duration_since(self.page_reveal_started).as_secs_f32() / 0.32).clamp(0.0, 1.0);
            self.motion.page_reveal = ease_out_cubic(progress);
            parent_dirty = true;
            if progress >= 1.0 {
                self.page_reveal_active = false;
                self.motion.page_reveal = 1.0;
            }
        }

        let (target, row) = self.hit_test_hover();
        if target != self.hover_target {
            self.hover_previous = self.hover_target;
            self.hover_target = target;
            self.hover_started = now;
            old_button_dirty = self.hover_previous;
            button_dirty = self.hover_target;
            if self.hover_previous >= ID_NAV_BASE
                && self.hover_previous < ID_NAV_BASE + NAV_LABELS.len() as u16
            {
                nav_dirty = true;
            }
            if self.hover_target >= ID_NAV_BASE
                && self.hover_target < ID_NAV_BASE + NAV_LABELS.len() as u16
            {
                nav_dirty = true;
            }
        }
        if row != self.row_hover_target {
            self.row_hover_previous = self.row_hover_target;
            self.row_hover_target = row;
            self.row_hover_started = now;
            list_dirty = true;
            let _ = self.row_hover_previous;
        }

        let hover_t = (now.duration_since(self.hover_started).as_secs_f32() / 0.16).clamp(0.0, 1.0);
        let hover_ease = ease_out_cubic(hover_t);
        self.motion.hover_id = self.hover_target;
        self.motion.hover_amount = if self.hover_target == 0 { 0.0 } else { hover_ease };
        self.motion.hover_old_id = self.hover_previous;
        self.motion.hover_old_amount = if self.hover_previous == 0 { 0.0 } else { 1.0 - hover_ease };

        let row_t = (now.duration_since(self.row_hover_started).as_secs_f32() / 0.18).clamp(0.0, 1.0);
        self.motion.row_hover = self.row_hover_target;
        self.motion.row_hover_amount = if self.row_hover_target < 0 { 0.0 } else { ease_out_cubic(row_t) };

        let busy = self.nav_animating
            || self.page_reveal_active
            || hover_t < 1.0
            || (row_t < 1.0 && self.row_hover_target >= 0);
        self.set_motion_fast(busy);

        if hover_t < 1.0 {
            if self.hover_target != 0 {
                button_dirty = self.hover_target;
            }
            if self.hover_previous != 0 {
                old_button_dirty = self.hover_previous;
            }
            if (self.hover_target >= ID_NAV_BASE
                && self.hover_target < ID_NAV_BASE + NAV_LABELS.len() as u16)
                || (self.hover_previous >= ID_NAV_BASE
                    && self.hover_previous < ID_NAV_BASE + NAV_LABELS.len() as u16)
            {
                nav_dirty = true;
            }
        }
        if row_t < 1.0 && self.row_hover_target >= 0 {
            list_dirty = true;
        }
        if self.page == Page::Projects {
            if let Ok(list) = unsafe { GetDlgItem(self.hwnd, ID_PROJECT_LIST as i32) } {
                let top = unsafe { SendMessageW(list, 0x018E, WPARAM(0), LPARAM(0)).0 as i32 };
                if top != LIST_TOP.with(|slot| slot.get()) {
                    LIST_TOP.with(|slot| slot.set(top));
                    parent_dirty = true;
                }
            }
            if let Ok(detail) = unsafe { GetDlgItem(self.hwnd, ID_PROJECT_DETAIL as i32) } {
                let first = unsafe { SendMessageW(detail, 0x00CE, WPARAM(0), LPARAM(0)).0 as i32 };
                if first != DETAIL_TOP.with(|slot| slot.get()) {
                    DETAIL_TOP.with(|slot| slot.set(first));
                    parent_dirty = true;
                }
            }
        }

        self.publish_motion();
        if nav_finished {
            self.repaint_nav();
        }

        unsafe {
            if parent_dirty {
                let _ = InvalidateRect(self.hwnd, None, false);
            }
            if nav_dirty {
                self.invalidate_nav();
            }
            if button_dirty != 0 {
                self.invalidate_button(button_dirty);
            }
            if old_button_dirty != 0 && old_button_dirty != button_dirty {
                self.invalidate_button(old_button_dirty);
            }
            if list_dirty {
                if let Ok(hwnd) = GetDlgItem(self.hwnd, ID_PROJECT_LIST as i32) {
                    let _ = InvalidateRect(hwnd, None, false);
                }
            }
        }
    }

    fn field(
        &mut self,
        text: &str,
        x: i32,
        y: i32,
        width: i32,
        height: i32,
        id: u16,
        multiline: bool,
        readonly: bool,
    ) -> HWND {
        let font = self.fonts.ui;
        self.field_with_font(text, x, y, width, height, id, font, multiline, readonly)
    }

    fn field_mono(
        &mut self,
        text: &str,
        x: i32,
        y: i32,
        width: i32,
        height: i32,
        id: u16,
        multiline: bool,
        readonly: bool,
    ) -> HWND {
        let font = self.fonts.mono;
        self.field_with_font(text, x, y, width, height, id, font, multiline, readonly)
    }

    fn field_with_font(
        &mut self,
        text: &str,
        x: i32,
        y: i32,
        width: i32,
        height: i32,
        id: u16,
        font: HFONT,
        multiline: bool,
        readonly: bool,
    ) -> HWND {
        self.field_rects.push((id, x, y, width, height));
        let edit = widgets::edit_flat(
            self.hwnd,
            self.instance,
            text,
            x + 4,
            y + 3,
            width - 8,
            height - 6,
            id,
            font,
            multiline,
            readonly,
        );
        let empty = wide("");
        unsafe {
            let _ = SetWindowTheme(edit, PCWSTR(empty.as_ptr()), PCWSTR(empty.as_ptr()));
        }
        install_wheel_subclass(edit);
        self.add(edit);
        unsafe {
            SendMessageW(edit, 0x0443, WPARAM(0), LPARAM(COLOR_FIELD as isize));
            if multiline && id == ID_UPDATE_NOTES {
                let _ = ShowScrollBar(edit, 1, 0);
            }
        }
        edit
    }

    fn list_panel(&mut self, x: i32, y: i32, width: i32, height: i32, id: u16) -> HWND {
        self.field_rects.push((id, x, y, width, height));
        let list = widgets::listbox_flat(
            self.hwnd,
            self.instance,
            x + 4,
            y + 4,
            width - 20,
            height - 8,
            id,
            self.fonts.ui,
        );
        install_wheel_subclass(list);
        self.add(list);
        widgets::list_set_item_height(list, widgets::px(34));
        list
    }

    fn create_nav(&mut self) {
        let width = NAV_BUTTON_WIDTH * NAV_LABELS.len() as i32;
        let _hwnd = widgets::control(
            self.hwnd,
            self.instance,
            "BUTTON",
            "",
            WS_CHILD_VISIBLE | WS_TABSTOP | 0x0000_000B,
            NAV_START,
            14,
            width,
            36,
            ID_NAV_BASE,
            self.fonts.bold,
        );
        // One owner-drawn strip for the whole navigation bar keeps the moving
        // pill and every label inside a single paint pass, so nothing flickers
        // or clears between per-button invalidation.
    }

    fn destroy_page(&mut self) {
        for hwnd in self.controls.drain(..) {
            unsafe {
                let _ = DestroyWindow(hwnd);
            }
        }
        self.field_rects.clear();
        self.focused_field = None;
        unsafe {
            let hdc = GetDC(self.hwnd);
            let mut client = RECT::default();
            let _ = GetClientRect(self.hwnd, &mut client);
            let _ = FillRect(hdc, &client, self.bg_brush);
            let _ = ReleaseDC(self.hwnd, hdc);
        }
    }

    fn navigate(&mut self, page: Page) {
        if self.page == page && self.page_ready {
            return;
        }
        if self.page != page {
            self.status = "就绪".to_string();
        }
        let previous = self.page.index() as usize;
        self.page = page;
        self.page_ready = false;
        set_nav_page(page);
        if previous != page.index() as usize || !self.page_ready {
            self.motion.page_reveal = 1.0;
            self.page_reveal_active = false;
        }
        self.start_nav_animation(previous, page.index() as usize);
        CARD_RECTS.with(|slot| *slot.borrow_mut() = self.card_rects().to_vec());
        if page == Page::Projects {
            self.project_preview = Some(self.project.clone());
        }
        if page != Page::Launch {
            self.project_menu_open = false;
        }
        self.destroy_page();
        match page {
            Page::Launch => self.render_launch(),
            Page::Projects => self.render_projects(),
            Page::Update => self.render_update(),
            Page::Diagnostics => self.render_diagnostics(),
            Page::Logs => self.render_logs(),
            Page::Settings => self.render_settings(),
        }
        self.page_ready = true;
        self.publish_motion();
        self.invalidate_all();
        unsafe {
            let _ = RedrawWindow(
                self.hwnd,
                None,
                None,
                REDRAW_WINDOW_FLAGS(0x0001 | 0x0020 | 0x0080),
            );
        }
    }

    fn invalidate_all(&self) {
        unsafe {
            let _ = windows::Win32::Graphics::Gdi::InvalidateRect(self.hwnd, None, true);
            if let Ok(nav) = GetDlgItem(self.hwnd, ID_NAV_BASE as i32) {
                let _ = windows::Win32::Graphics::Gdi::InvalidateRect(nav, None, true);
            }
        }
    }

    fn refresh_checks(&mut self) {
        self.sync_launch();
        let preview = launch::command_line(&self.state, &self.project, &self.paths)
            .map(|(line, _)| line)
            .unwrap_or_else(|error| format!("⚠ {error}"));
        widgets::set_text(widgets::child(self.hwnd, ID_PREVIEW_EDIT), &preview);
        self.catalog_error = self.catalog.error.clone();
        let mut status = Vec::new();
        if launch::find_runtime(&self.project, &self.paths).is_none() {
            status.push("运行库未找到");
        }
        if launch::find_game_exe(&self.paths).is_none() {
            status.push("游戏本体未找到");
        }
        if !self.paths.game_dir().is_dir() {
            status.push("游戏目录不存在");
        }
        if status.is_empty() {
            self.status = "检查通过，可以尝试启动。".into();
        } else {
            self.status = status.join("；");
        }
        widgets::set_text(widgets::child(self.hwnd, ID_LAUNCH_STATUS), &self.status);
    }

    fn sync_launch(&mut self) {
        let template = widgets::get_text(widgets::child(self.hwnd, ID_TEMPLATE_EDIT));
        let extra = widgets::get_text(widgets::child(self.hwnd, ID_EXTRA_ARGS_EDIT));
        self.state.arguments_template = template;
        self.state.extra_args = extra;
    }

    fn save_state(&mut self, message: &str) {
        match self.state.save(&self.paths.state_file()) {
            Ok(()) => {
                log::info("状态已保存");
                self.status = message.into();
            }
            Err(error) => {
                self.status = error.clone();
                log::error(&error);
            }
        }
    }

    fn start_catalog_refresh(&mut self) {
        if self.catalog_running {
            return;
        }
        self.catalog_running = true;
        self.status = "正在刷新 PortWatch 数据…".into();
        let tx = self.catalog_tx.clone();
        let cache = self.paths.cache_file();
        let hwnd_raw = self.hwnd.0 as isize;
        thread::spawn(move || {
            let catalog = portwatch::fetch_catalog(&cache);
            let _ = tx.send(catalog);
            unsafe {
                let hwnd = HWND(hwnd_raw as *mut c_void);
                let _ = PostMessageW(hwnd, WM_APP_CATALOG, WPARAM(0), LPARAM(0));
            }
        });
    }

    fn poll_catalog(&mut self) {
        let mut latest = None;
        while let Ok(catalog) = self.catalog_rx.try_recv() {
            latest = Some(catalog);
        }
        self.catalog_running = false;
        if let Some(catalog) = latest {
            if !catalog.projects.is_empty() {
                self.catalog_error = catalog.error.clone();
                self.catalog = catalog;
                let catalog = self.catalog.clone();
                let state = self.state.clone();
                self.project = resolve_project(&catalog, &state, &self.paths);
                self.state.project_id = self.project.id.clone();
                if !self.state.custom_arguments {
                    self.state.arguments_template = self.project.adapter.arguments_template.clone();
                }
                self.status = format!(
                    "PortWatch 数据已更新：{} 个项目（{}）。",
                    self.catalog.projects.len(),
                    self.catalog.source
                );
                self.save_state("状态已保存");
                if self.page == Page::Projects {
                    self.navigate(Page::Projects);
                } else {
                    unsafe {
                        let _ = windows::Win32::Graphics::Gdi::InvalidateRect(self.hwnd, None, true);
                    }
                }
            } else {
                self.catalog_error = catalog.error.clone();
                self.status = if catalog.error.is_empty() {
                    "PortWatch 数据为空。".into()
                } else {
                    catalog.error
                };
            }
        }
    }

    fn check_update(&mut self) {
        if matches!(self.update_ui, UpdateUi::Checking | UpdateUi::Downloading) {
            return;
        }
        self.status = "正在检查更新…".into();
        self.update_ui = UpdateUi::Checking;
        self.navigate(Page::Update);
        let tx = self.update_tx.clone();
        let hwnd_raw = self.hwnd.0 as isize;
        thread::spawn(move || {
            let result = update::check_update();
            let _ = tx.send(UpdateEvent::Checked(result));
            unsafe {
                let hwnd = HWND(hwnd_raw as *mut c_void);
                let _ = PostMessageW(hwnd, WM_APP_UPDATE, WPARAM(0), LPARAM(0));
            }
        });
    }

    fn poll_update(&mut self) {
        let mut events = Vec::new();
        while let Ok(event) = self.update_rx.try_recv() {
            events.push(event);
        }
        for event in events {
            match event {
                UpdateEvent::Checked(Ok(Some(info))) => {
                    self.status = format!("发现新版本 {}。", info.tag);
                    self.update_ui = UpdateUi::Available(info);
                }
                UpdateEvent::Checked(Ok(None)) => {
                    self.status = "已是最新版本。".into();
                    self.update_ui = UpdateUi::Latest;
                }
                UpdateEvent::Checked(Err(error)) => {
                    log::warn(&error);
                    self.status = format!("检查更新失败：{error}");
                    self.update_ui = UpdateUi::Failed(error);
                }
                UpdateEvent::Installed(Ok(())) => {
                    self.status = "新版本已启动，正在退出旧版本…".into();
                    unsafe {
                        PostQuitMessage(0);
                    }
                }
                UpdateEvent::Installed(Err(error)) => {
                    log::error(&error);
                    self.status = format!("安装更新失败：{error}");
                    self.update_ui = UpdateUi::Failed(error);
                }
                UpdateEvent::DownloadProgress { downloaded, total } => {
                    let prefix = if self.runtime_downloading {
                        "正在下载 XMEM 运行库"
                    } else if self.project_task == Some(ProjectTask::Download) {
                        "正在下载程序"
                    } else {
                        "正在下载"
                    };
                    let done = downloaded / 1024 / 1024;
                    let progress = if total > 0 {
                        let total = (total + 1024 * 1024 - 1) / 1024 / 1024;
                        format!("{done}/{total}MB")
                    } else {
                        format!("{done}MB")
                    };
                    self.status = format!("{prefix}：{progress}");
                    self.update_page_status();
                    self.update_download_button(&progress);
                }
                UpdateEvent::Runtime(Ok(build)) => {
                    self.runtime_downloading = false;
                    self.status = format!(
                        "XMEM 运行库已更新：nightly · {:.1} MB · SHA-256 {}",
                        build.size as f64 / 1024.0 / 1024.0,
                        &build.sha256[..12.min(build.sha256.len())]
                    );
                    log::info(&format!(
                        "XMEM 运行库已下载：{}（{}）",
                        build.path.display(),
                        build.sha256
                    ));
                    if matches!(self.page, Page::Launch | Page::Settings) {
                        self.reload_current_page();
                    }
                }
                UpdateEvent::Runtime(Err(error)) => {
                    self.runtime_downloading = false;
                    log::warn(&format!("下载 XMEM 运行库失败：{error}"));
                    self.status = format!("下载 XMEM 运行库失败：{error}");
                    if matches!(self.page, Page::Launch | Page::Settings) {
                        self.reload_current_page();
                    }
                }
                UpdateEvent::ProjectBuild(Ok(build)) => {
                    self.project_task = None;
                    self.status = format!(
                        "程序已下载：{} · {:.1} MB · runtime/{}",
                        build.tag,
                        build.size as f64 / 1024.0 / 1024.0,
                        build.project_id
                    );
                    log::info(&format!(
                        "项目程序已下载：{}（{}）",
                        build.path.display(),
                        build.sha256
                    ));
                    self.refresh_project_actions();
                }
                UpdateEvent::ProjectBuild(Err(error)) => {
                    self.project_task = None;
                    log::warn(&format!("下载项目程序失败：{error}"));
                    self.status = format!("下载失败：{error}");
                    self.refresh_project_actions();
                }
                UpdateEvent::ProjectCheck(Ok(check)) => {
                    self.project_task = None;
                    self.status = format!("{}：{}", check.project_id, check.message);
                    log::info(&format!(
                        "项目更新检测：{} {}（{}）",
                        check.project_id, check.tag, check.message
                    ));
                    self.refresh_project_actions();
                }
                UpdateEvent::ProjectCheck(Err(error)) => {
                    self.project_task = None;
                    log::warn(&format!("检测项目更新失败：{error}"));
                    self.status = format!("检测更新失败：{error}");
                    self.refresh_project_actions();
                }
            }
        }
        if self.page == Page::Update && !self.runtime_downloading {
            self.navigate(Page::Update);
        } else if self.page == Page::Projects {
            self.invalidate_all();
        }
    }

    fn reload_current_page(&mut self) {
        self.page_ready = false;
        self.navigate(self.page);
    }

    fn start_runtime_download(&mut self) {
        if self.runtime_downloading || self.project_task.is_some() {
            return;
        }
        self.runtime_downloading = true;
        self.status = "正在下载 XMEM 每日构建…".into();
        self.reload_current_page();
        let tx = self.update_tx.clone();
        let progress_tx = tx.clone();
        let paths = self.paths.clone();
        let hwnd_raw = self.hwnd.0 as isize;
        thread::spawn(move || {
            let mut on_progress = move |downloaded: u64, total: u64| {
                let _ = progress_tx.send(UpdateEvent::DownloadProgress { downloaded, total });
                unsafe {
                    let hwnd = HWND(hwnd_raw as *mut c_void);
                    let _ = PostMessageW(hwnd, WM_APP_UPDATE, WPARAM(0), LPARAM(0));
                }
            };
            let result = runtime::download_xmem_runtime(&paths, &mut on_progress);
            let _ = tx.send(UpdateEvent::Runtime(result));
            unsafe {
                let hwnd = HWND(hwnd_raw as *mut c_void);
                let _ = PostMessageW(hwnd, WM_APP_UPDATE, WPARAM(0), LPARAM(0));
            }
        });
    }

    fn start_install(&mut self, info: UpdateInfo) {
        self.status = "正在下载更新…".into();
        self.update_ui = UpdateUi::Downloading;
        self.navigate(Page::Update);
        let tx = self.update_tx.clone();
        let hwnd_raw = self.hwnd.0 as isize;
        let dir = self.paths.update.clone();
        thread::spawn(move || {
            let result = update::download_and_verify(&info, &dir)
                .and_then(|path| update::install_and_restart(&path));
            let _ = tx.send(UpdateEvent::Installed(result));
            unsafe {
                let hwnd = HWND(hwnd_raw as *mut c_void);
                let _ = PostMessageW(hwnd, WM_APP_UPDATE, WPARAM(0), LPARAM(0));
            }
        });
    }
}

fn resolve_project(catalog: &Catalog, state: &State, _paths: &Paths) -> Project {
    let choose = |id: &str| catalog.projects.iter().find(|project| project.id == id).cloned();
    if let Some(project) = choose(&state.project_id) {
        return project;
    }
    if let Some(project) = choose("victory-nvidia") {
        return project;
    }
    catalog
        .projects
        .iter()
        .find(|project| project.is_victory_family() && project.score.playable && project.status == "公开")
        .or_else(|| catalog.projects.first())
        .cloned()
        .unwrap_or_else(|| Project {
            id: "custom".into(),
            name: "自定义项目".into(),
            adapter: crate::core::adapters::Adapter::custom(),
            ..Project::default()
        })
}

impl App {
    fn render_launch(&mut self) {
        let title = widgets::label(
            self.hwnd, self.instance, "启动", 36, 82, 600, 34, self.fonts.title,
        );
        self.add(title);
        let subtitle = if self.project.id == runtime::XMEM_PROJECT_ID {
            format!("{} · XMEM 每日构建 · Windows x86_64 · 启动页可下载运行库", self.project.name)
        } else if self.project.source_only {
            format!("{} · 仅源码分支 · 不提供 Windows 启动", self.project.name)
        } else if self.project.tier == "candidate" {
            format!(
                "{} · PortWatch 候选 · 未评分 · {}",
                self.project.name, self.project.adapter.label
            )
        } else {
            format!(
                "{} · {} · 评分 {:.1} · {}",
                self.project.name,
                self.project.adapter.label,
                self.project.score.score,
                self.project.score.reached_label
            )
        };
        let subtitle = widgets::label(
            self.hwnd, self.instance, &subtitle, 36, 112, 1100, 24, self.fonts.ui,
        );
        self.add(subtitle);

        let downloaded = self.downloaded_projects();
        self.launch_projects = downloaded.clone();
        let selector_label = widgets::label(
            self.hwnd, self.instance, "当前项目", 36, 146, 90, 24, self.fonts.ui,
        );
        self.add(selector_label);
        let selector_text = if let Some(project) = downloaded
            .iter()
            .find(|project| project.id == self.project.id)
        {
            format!("{}  ·  {}    ▼", project.name, project.id)
        } else if downloaded.is_empty() {
            "暂无已下载项目".to_string()
        } else {
            "选择已下载项目    ▼".to_string()
        };
        let selector = widgets::button(
            self.hwnd, self.instance, &selector_text, 132, 142, 560, 30, ID_LAUNCH_PROJECT,
            self.fonts.ui,
        );
        if downloaded.is_empty() {
            unsafe { let _ = EnableWindow(selector, 0); }
        }
        self.add(selector);
        let download_hint = if downloaded.is_empty() {
            "暂无已下载项目，请到项目页下载"
        } else if !downloaded.iter().any(|project| project.id == self.project.id) {
            "当前项目未下载，请选择已下载项目"
        } else {
            "仅显示已下载到 runtime 的项目"
        };
        let selector_hint = widgets::label(
            self.hwnd, self.instance, download_hint, 704, 146, 410, 24, self.fonts.ui,
        );
        self.add(selector_hint);

        let runtime_dir = self.paths.runtime_dir(&self.project.id);
        let runtime_text = launch::find_runtime(&self.project, &self.paths)
            .map(|path| path.display().to_string())
            .unwrap_or_else(|| {
                let name = self
                    .project
                    .adapter
                    .exe_names
                    .first()
                    .cloned()
                    .unwrap_or_else(|| "victory.exe".into());
                format!("{}\u{FF08}未找到\u{FF09}", runtime_dir.join(name).display())
            });
        let game_exe_text = launch::find_game_exe(&self.paths)
            .map(|path| path.display().to_string())
            .unwrap_or_else(|| {
                format!(
                    "{}\u{FF08}未找到\u{FF09}",
                    self.paths.game_dir().join(launch::GAME_EXE_NAME).display()
                )
            });
        for (text, y, value) in [
            ("运行库", 234, runtime_text),
            ("游戏本体", 268, game_exe_text),
        ] {
            let label = widgets::label(
                self.hwnd, self.instance, text, 40, y, 90, 26, self.fonts.ui,
            );
            self.add(label);
            let value = widgets::label(
                self.hwnd, self.instance, &shorten_path(&value, 118), 136, y, 1000, 26, self.fonts.ui,
            );
            self.add(value);
        }
        let note = widgets::label(
            self.hwnd,
            self.instance,
            "运行库按项目放 runtime\\<项目ID>；游戏本体所有项目共用 games\\game_scarlett_master.exe。",
            40,
            298,
            1080,
            26,
            self.fonts.ui,
        );
        self.add(note);

        let template_label = widgets::label(
            self.hwnd, self.instance, "参数模板（占位符：{gameDir} {gameExe} {gameName} {projectId} {projectName}）",
            40, 390, 760, 26, self.fonts.ui,
        );
        self.add(template_label);
        let template_text = self.state.arguments_template.clone();
        let template_edit = self.field_mono(
            &template_text, 40, 420, 880, 30, ID_TEMPLATE_EDIT, false, false,
        );
        self.add(template_edit);
        let template_reset = widgets::button(
            self.hwnd, self.instance, "套用内置模板", 930, 420, 120, 30, ID_TEMPLATE_RESET,
            self.fonts.ui,
        );
        self.add(template_reset);

        let extra_label = widgets::label(
            self.hwnd, self.instance, "附加参数（额外追加，按 Windows 命令行规则拆分）",
            40, 458, 700, 26, self.fonts.ui,
        );
        self.add(extra_label);
        let extra_text = self.state.extra_args.clone();
        let extra_edit = self.field_mono(
            &extra_text, 40, 488, 1010, 30, ID_EXTRA_ARGS_EDIT, false, false,
        );
        self.add(extra_edit);

        let preview_label = widgets::label(
            self.hwnd, self.instance, "命令预览", 40, 526, 200, 26, self.fonts.ui,
        );
        self.add(preview_label);
        let preview = launch::command_line(&self.state, &self.project, &self.paths)
            .map(|(line, _)| line)
            .unwrap_or_else(|error| format!("⚠ {error}"));
        let preview_edit = self.field(
            &preview, 40, 556, 1010, 46, ID_PREVIEW_EDIT, true, true,
        );
        self.add(preview_edit);

        let launch_button = widgets::button(
            self.hwnd, self.instance, "启动游戏", 40, 610, 160, 34, ID_LAUNCH_BUTTON,
            self.fonts.bold,
        );
        if self.project.source_only {
            widgets::set_text(launch_button, "仅源码，不可启动");
            unsafe {
                EnableWindow(launch_button, 0);
            }
        }
        self.add(launch_button);
        let save_button = widgets::button(
            self.hwnd, self.instance, "保存配置", 212, 610, 110, 34, ID_SAVE_BUTTON, self.fonts.ui,
        );
        self.add(save_button);
        let check_button = widgets::button(
            self.hwnd, self.instance, "重新检查", 334, 610, 110, 34, ID_CHECK_BUTTON, self.fonts.ui,
        );
        self.add(check_button);
        let data_button = widgets::button(
            self.hwnd, self.instance, "打开数据目录", 456, 610, 130, 34, ID_OPEN_DATA_BUTTON,
            self.fonts.ui,
        );
        self.add(data_button);

        if self.project.id == runtime::XMEM_PROJECT_ID {
            let download_button = widgets::button(
                self.hwnd,
                self.instance,
                if self.runtime_downloading { "正在下载…" } else { "下载 XMEM 运行库" },
                600,
                610,
                170,
                34,
                ID_RUNTIME_DOWNLOAD,
                self.fonts.ui,
            );
            if self.runtime_downloading {
                unsafe {
                    let _ = EnableWindow(download_button, 0);
                }
            }
            self.add(download_button);
        }

        let status = widgets::control(
            self.hwnd,
            self.instance,
            "STATIC",
            &self.status,
            widgets::WS_CHILD_VISIBLE,
            40,
            660,
            1100,
            46,
            ID_LAUNCH_STATUS,
            self.fonts.ui,
        );
        self.add(status);

        if self.project_menu_open && !self.launch_projects.is_empty() {
            let rows = self.launch_projects.len() as i32;
            let menu_height = (rows * 32 + 6).min(240);
            let menu = widgets::listbox_flat(
                self.hwnd, self.instance, 132, 176, 560, menu_height, ID_LAUNCH_PROJECT_LIST,
                self.fonts.ui,
            );
            widgets::list_set_item_height(menu, widgets::px(30));
            self.add(menu);
            unsafe {
                let _ = SetWindowPos(menu, HWND::default(), 0, 0, 0, 0, 0x0002 | 0x0001 | 0x0010);
            }
            for project in &self.launch_projects {
                widgets::list_add(menu, &format!("{}  ·  {}", project.name, project.id));
            }
            if let Some(index) = self
                .launch_projects
                .iter()
                .position(|project| project.id == self.project.id)
            {
                widgets::list_select(menu, index as i32);
            }
            unsafe {
                let _ = SetFocus(self.hwnd);
            }
        }
    }

    fn render_projects(&mut self) {
        let title = widgets::label(
            self.hwnd, self.instance, "项目库", 36, 82, 600, 34, self.fonts.title,
        );
        self.add(title);
        let subtitle = widgets::label(
            self.hwnd, self.instance, "仅浏览与下载；评分只用于筛选，当前项目请在启动页选择。",
            36, 112, 1100, 24, self.fonts.ui,
        );
        self.add(subtitle);

        let search_text = self.search.clone();
        let search = self.field(
            &search_text, 24, 148, 330, 28, ID_PROJECT_SEARCH, false, false,
        );
        widgets::set_cue_banner(search, "搜索项目名称、ID 或简介");
        self.add(search);
        let active_filter = self.filter.min(PROJECT_FILTER_IDS.len() - 1);
        FILTER_PAINT.with(|slot| slot.set(active_filter));
        for (index, label) in PROJECT_FILTER_LABELS.iter().enumerate() {
            let filter = widgets::button(
                self.hwnd,
                self.instance,
                label,
                366 + index as i32 * 58,
                148,
                54,
                28,
                PROJECT_FILTER_IDS[index],
                self.fonts.ui,
            );
            self.add(filter);
        }
        let refresh = widgets::button(
            self.hwnd, self.instance, "刷新", 606, 148, 92, 28, ID_PROJECT_REFRESH,
            self.fonts.ui,
        );
        self.add(refresh);
        let stats = widgets::label(
            self.hwnd, self.instance, &self.project_stats(), 710, 152, 450, 24, self.fonts.ui,
        );
        self.add(stats);

        for (text, x, width) in [
            ("评分", 34, 46),
            ("项目", 90, 200),
            ("状态", 306, 84),
            ("可玩", 398, 64),
            ("帧率 / 画面 / 内存 / GPU / 平台", 478, 300),
        ] {
            let header = widgets::label(
                self.hwnd, self.instance, text, x, 198, width, 20, self.fonts.bold,
            );
            self.add(header);
        }
        let list = self.list_panel(24, 218, 740, 362, ID_PROJECT_LIST);
        self.add(list);
        self.fill_project_list();

        let repo = widgets::button(
            self.hwnd, self.instance, "打开仓库", 24, 590, 120, 30, ID_PROJECT_REPO, self.fonts.ui,
        );
        self.add(repo);
        let proof = widgets::button(
            self.hwnd, self.instance, "打开证据", 156, 590, 120, 30, ID_PROJECT_PROOF, self.fonts.ui,
        );
        self.add(proof);
        let download_text = if self.project_task == Some(ProjectTask::Download) {
            "下载中…"
        } else {
            "下载程序"
        };
        let download = widgets::button(
            self.hwnd,
            self.instance,
            download_text,
            288,
            590,
            120,
            30,
            ID_PROJECT_DOWNLOAD,
            self.fonts.ui,
        );
        self.add(download);
        let check_text = if self.project_task == Some(ProjectTask::Check) {
            "检测中…"
        } else {
            "检测更新"
        };
        let check = widgets::button(
            self.hwnd,
            self.instance,
            check_text,
            420,
            590,
            120,
            30,
            ID_PROJECT_CHECK,
            self.fonts.ui,
        );
        self.add(check);
        let action_status = widgets::label_with_id(
            self.hwnd,
            self.instance,
            &self.status,
            24,
            628,
            744,
            24,
            ID_PROJECT_STATUS,
            self.fonts.ui,
        );
        self.add(action_status);

        let detail_label = widgets::label(
            self.hwnd, self.instance, "项目详情", 780, 182, 200, 20, self.fonts.bold,
        );
        self.add(detail_label);
        let preview = self.project_preview.clone().unwrap_or_else(|| self.project.clone());
        let detail_text = self.project_detail_for(&preview);
        let detail = self.field(
            &detail_text, 780, 206, 356, 374, ID_PROJECT_DETAIL, true, true,
        );
        self.add(detail);
        self.refresh_project_actions();
    }

    fn project_stats(&self) -> String {
        let playable = self.catalog.projects.iter().filter(|project| project.score.playable).count();
        let candidates = self.catalog.projects.iter().filter(|project| project.tier == "candidate").count();
        let nuked = self.catalog.projects.iter().filter(|project| project.status == "已下架").count();
        format!(
            "{} 个项目 · {} 可游玩 · {} 候选 · {} 已下架",
            self.catalog.projects.len(),
            playable,
            candidates,
            nuked
        )
    }

    fn filtered_indices(&self) -> Vec<usize> {
        let needle = self.search.trim().to_lowercase();
        let mut indices: Vec<usize> = self
            .catalog
            .projects
            .iter()
            .enumerate()
            .filter(|(_, project)| {
                let matches_text = needle.is_empty()
                    || project.name.to_lowercase().contains(&needle)
                    || project.id.to_lowercase().contains(&needle)
                    || project.summary.to_lowercase().contains(&needle);
                let matches_filter = match self.filter {
                    1 => project.score.playable,
                    2 => project.status == "公开",
                    3 => project.status == "已下架",
                    _ => true,
                };
                matches_text && matches_filter
            })
            .map(|(index, _)| index)
            .collect();
        indices.sort_by(|left, right| {
            let left_project = &self.catalog.projects[*left];
            let right_project = &self.catalog.projects[*right];
            Self::project_rank_score(right_project)
                .total_cmp(&Self::project_rank_score(left_project))
                .then_with(|| {
                    left_project
                        .name
                        .to_lowercase()
                        .cmp(&right_project.name.to_lowercase())
                })
        });
        indices
    }

    fn project_rank_score(project: &Project) -> f64 {
        Self::project_score(project).unwrap_or(f64::NEG_INFINITY)
    }

    fn project_score(project: &Project) -> Option<f64> {
        let score = project.score.score;
        if score > 0.0 {
            Some(score)
        } else {
            project.lab_score.filter(|value| *value > 0.0)
        }
    }

    fn fill_project_list(&mut self) {
        let list = widgets::child(self.hwnd, ID_PROJECT_LIST);
        if list.0.is_null() {
            return;
        }
        widgets::list_clear(list);
        LIST_TOP.with(|slot| slot.set(0));
        DETAIL_TOP.with(|slot| slot.set(0));
        let indices = self.filtered_indices();
        for index in &indices {
            let project = &self.catalog.projects[*index];
            let score = match Self::project_score(project) {
                Some(score) => format!("{:.1}", score),
                None => "—".to_string(),
            };
            let playable = if project.source_only {
                "仅源码"
            } else if project.id == runtime::XMEM_PROJECT_ID {
                "每日构建"
            } else if project.tier == "candidate" {
                "候选"
            } else if project.score.playable {
                "可玩"
            } else {
                "不可玩"
            };
            let row = format!(
                "{}	{}	{}	{}	{}",
                score,
                truncate(&project.name, 22),
                project.status,
                playable,
                Self::project_metrics_line(project)
            );
            widgets::list_add(list, &row);
        }
        let selected_id = self
            .project_preview
            .as_ref()
            .map(|project| project.id.as_str())
            .unwrap_or(self.project.id.as_str());
        if let Some(position) = self
            .catalog
            .projects
            .iter()
            .position(|project| project.id == selected_id)
            .and_then(|index| indices.iter().position(|candidate| *candidate == index))
        {
            widgets::list_select(list, position as i32);
        }
        unsafe {
            if let Ok(stats) = GetDlgItem(self.hwnd, ID_PROJECT_STATS as i32) {
                widgets::set_text(stats, &self.project_stats());
            }
            let _ = InvalidateRect(self.hwnd, None, true);
        }
    }

    fn refresh_project_actions(&self) {
        if self.page != Page::Projects {
            return;
        }
        let busy = self.project_task.is_some();
        let download_text = if self.project_task == Some(ProjectTask::Download) {
            "下载中…"
        } else {
            "下载程序"
        };
        let check_text = if self.project_task == Some(ProjectTask::Check) {
            "检测中…"
        } else {
            "检测更新"
        };
        unsafe {
            if let Ok(button) = GetDlgItem(self.hwnd, ID_PROJECT_DOWNLOAD as i32) {
                widgets::set_text(button, download_text);
                let _ = EnableWindow(button, if busy { 0 } else { 1 });
                let _ = InvalidateRect(button, None, false);
            }
            if let Ok(button) = GetDlgItem(self.hwnd, ID_PROJECT_CHECK as i32) {
                widgets::set_text(button, check_text);
                let _ = EnableWindow(button, if busy { 0 } else { 1 });
                let _ = InvalidateRect(button, None, false);
            }
            if let Ok(status) = GetDlgItem(self.hwnd, ID_PROJECT_STATUS as i32) {
                widgets::set_text(status, &self.status);
                let _ = InvalidateRect(status, None, false);
            }
            if let Ok(detail) = GetDlgItem(self.hwnd, ID_PROJECT_DETAIL as i32) {
                widgets::set_text(detail, &self.project_detail_for(self.active_project()));
                let _ = InvalidateRect(detail, None, false);
            }
        }
    }

    fn update_page_status(&self) {
        let id = match self.page {
            Page::Launch => ID_LAUNCH_STATUS,
            Page::Projects => ID_PROJECT_STATUS,
            Page::Update => ID_UPDATE_STATUS,
            Page::Diagnostics => ID_DIAG_STATUS,
            Page::Logs => ID_LOGS_STATUS,
            Page::Settings => ID_SET_STATUS,
        };
        unsafe {
            if let Ok(status) = GetDlgItem(self.hwnd, id as i32) {
                widgets::set_text(status, &self.status);
                let _ = InvalidateRect(status, None, false);
            }
        }
    }

    fn update_download_button(&self, progress: &str) {
        let id = if self.runtime_downloading {
            match self.page {
                Page::Launch => Some(ID_RUNTIME_DOWNLOAD),
                Page::Settings => Some(ID_SET_DOWNLOAD),
                _ => None,
            }
        } else if self.project_task == Some(ProjectTask::Download) {
            Some(ID_PROJECT_DOWNLOAD)
        } else {
            None
        };
        let Some(id) = id else {
            return;
        };
        unsafe {
            if let Ok(button) = GetDlgItem(self.hwnd, id as i32) {
                widgets::set_text(button, progress);
                let _ = InvalidateRect(button, None, false);
            }
        }
    }

    fn start_project_download(&mut self) {
        if self.project_task.is_some() || self.runtime_downloading {
            return;
        }
        let project = self.active_project().clone();
        self.project_task = Some(ProjectTask::Download);
        self.status = format!("正在下载「{}」的程序…", project.name);
        log::info(&format!("开始下载项目程序：{}", project.id));
        self.refresh_project_actions();
        let tx = self.update_tx.clone();
        let progress_tx = tx.clone();
        let paths = self.paths.clone();
        let hwnd_raw = self.hwnd.0 as isize;
        thread::spawn(move || {
            let mut on_progress = move |downloaded: u64, total: u64| {
                let _ = progress_tx.send(UpdateEvent::DownloadProgress { downloaded, total });
                unsafe {
                    let hwnd = HWND(hwnd_raw as *mut c_void);
                    let _ = PostMessageW(hwnd, WM_APP_UPDATE, WPARAM(0), LPARAM(0));
                }
            };
            let result = runtime::download_project_runtime(&paths, &project, &mut on_progress);
            let _ = tx.send(UpdateEvent::ProjectBuild(result));
            unsafe {
                let hwnd = HWND(hwnd_raw as *mut c_void);
                let _ = PostMessageW(hwnd, WM_APP_UPDATE, WPARAM(0), LPARAM(0));
            }
        });
    }

    fn start_project_check(&mut self) {
        if self.project_task.is_some() || self.runtime_downloading {
            return;
        }
        let project = self.active_project().clone();
        self.project_task = Some(ProjectTask::Check);
        self.status = format!("正在检测「{}」的更新…", project.name);
        log::info(&format!("开始检测项目更新：{}", project.id));
        self.refresh_project_actions();
        let tx = self.update_tx.clone();
        let paths = self.paths.clone();
        let hwnd_raw = self.hwnd.0 as isize;
        thread::spawn(move || {
            let result = runtime::check_project_runtime(&paths, &project);
            let _ = tx.send(UpdateEvent::ProjectCheck(result));
            unsafe {
                let hwnd = HWND(hwnd_raw as *mut c_void);
                let _ = PostMessageW(hwnd, WM_APP_UPDATE, WPARAM(0), LPARAM(0));
            }
        });
    }

    fn metric_frame_rate(project: &Project) -> String {
        if project.fps > 0.0 {
            format!("{:.1} FPS（平均）", project.fps)
        } else {
            "暂无实测数据".into()
        }
    }

    fn metric_fidelity(project: &Project) -> String {
        if project.render > 0.0 {
            format!("{:.0}% of Series X 画面", project.render.clamp(0.0, 1.0) * 100.0)
        } else {
            "暂无实测数据".into()
        }
    }

    fn metric_memory(project: &Project) -> String {
        if project.vram_gb > 0.0 || project.ram_gb > 0.0 {
            let mut parts = Vec::new();
            if project.vram_gb > 0.0 {
                parts.push(format!("{:.1} GB 显存", project.vram_gb));
            }
            if project.ram_gb > 0.0 {
                parts.push(format!("{:.0} GB 内存", project.ram_gb));
            }
            parts.join(" / ")
        } else {
            "暂无实测数据".into()
        }
    }

    fn metric_vendors(project: &Project) -> String {
        let vendors = if project.vendors.is_empty() {
            &project.gpu
        } else {
            &project.vendors
        };
        if vendors.is_empty() {
            "未标注".into()
        } else {
            vendors.join(" / ")
        }
    }

    fn metric_platforms(project: &Project) -> String {
        if project.platforms.is_empty() {
            "Windows".into()
        } else {
            project.platforms.join(" / ")
        }
    }

    fn project_metrics_line(project: &Project) -> String {
        let fps = if project.fps > 0.0 {
            format!("{:.0}fps", project.fps)
        } else {
            "—fps".into()
        };
        let fidelity = if project.render > 0.0 {
            format!("{:.0}%", project.render.clamp(0.0, 1.0) * 100.0)
        } else {
            "—%".into()
        };
        let memory = if project.vram_gb > 0.0 || project.ram_gb > 0.0 {
            format!("{:.0}/{:.0}G", project.vram_gb, project.ram_gb)
        } else {
            "—".into()
        };
        let vendors = if project.vendors.is_empty() {
            project.gpu.clone()
        } else {
            project.vendors.clone()
        };
        let vendor = if vendors.is_empty() {
            "—".into()
        } else {
            vendors
                .iter()
                .map(|value| match value.as_str() {
                    "NVIDIA" => "NV".to_string(),
                    "AMD" => "AMD".to_string(),
                    "Intel" => "Intel".to_string(),
                    other => other.to_string(),
                })
                .collect::<Vec<_>>()
                .join("/")
        };
        let platform = if project.platforms.is_empty() {
            "Win".to_string()
        } else {
            project
                .platforms
                .iter()
                .map(|value| match value.as_str() {
                    "Windows" => "Win".to_string(),
                    "Linux" => "Lin".to_string(),
                    other => other.to_string(),
                })
                .collect::<Vec<_>>()
                .join("/")
        };
        format!("{fps} {fidelity} {memory} {vendor} {platform}")
    }

    fn project_detail_for(&self, project: &Project) -> String {
        let mut detail = String::new();
        detail.push_str(&format!("{}\r\n{}\r\n", project.name, project.id));
        detail.push_str(&format!("状态：{}\r\n", project.status));
        if let Some(score) = Self::project_score(project) {
            detail.push_str(&format!(
                "评分：{:.1} / {}\r\n",
                score, project.score.reached_label
            ));
        } else if project.source_only {
            detail.push_str("评分：未评分（仅源码分支）\r\n");
        } else if project.id == runtime::XMEM_PROJECT_ID {
            detail.push_str("评分：未评分（每日构建）\r\n");
        } else if project.tier == "candidate" {
            detail.push_str("评分：未评分（PortWatch 候选）\r\n");
        } else {
            detail.push_str("评分：未评分\r\n");
        }
        if project.tier == "candidate" {
            detail.push_str("可游玩：未验证（候选）\r\n");
        } else {
            detail.push_str(&format!("可游玩：{}\r\n", if project.score.playable { "是" } else { "否" }));
        }
        detail.push_str(&format!("帧率：{}\r\n", Self::metric_frame_rate(project)));
        detail.push_str(&format!("画面：{}\r\n", Self::metric_fidelity(project)));
        detail.push_str(&format!("内存占用：{}\r\n", Self::metric_memory(project)));
        detail.push_str(&format!("显卡：{}\r\n", Self::metric_vendors(project)));
        detail.push_str(&format!("平台：{}\r\n", Self::metric_platforms(project)));
        detail.push_str(&format!("适配器：{}\r\n", project.adapter.label));
        detail.push_str(&format!("仓库：{}\r\n", if project.repo.is_empty() { "无" } else { project.repo.as_str() }));
        detail.push_str(&format!("程序目录：runtime/{}\r\n", project.id));
        detail.push_str(&format!(
            "本地程序：{}\r\n",
            runtime::local_build_summary(&self.paths, project)
        ));
        detail.push_str(&format!("分支依据：{}\r\n", project.based_on.join(", ")));
        detail.push_str("\r\n");
        detail.push_str(&project.summary);
        detail.push_str("\r\n\r\n");
        if !project.highlights.is_empty() {
            detail.push_str("亮点：\r\n");
            for item in &project.highlights {
                detail.push_str(&format!("· {item}\r\n"));
            }
        }
        if !project.blockers.is_empty() {
            detail.push_str("阻塞：\r\n");
            for item in &project.blockers {
                detail.push_str(&format!("· {item}\r\n"));
            }
        }
        if !project.status_detail.is_empty() {
            detail.push_str(&format!("\r\n状态说明：{}\r\n", project.status_detail));
        }
        detail
    }

    fn select_project_preview(&mut self) {
        let list = widgets::child(self.hwnd, ID_PROJECT_LIST);
        let index = widgets::list_index(list);
        if index < 0 {
            return;
        }
        let indices = self.filtered_indices();
        if let Some(project_index) = indices.get(index as usize) {
            let project = self.catalog.projects[*project_index].clone();
            self.project_preview = Some(project.clone());
            self.status = format!("正在查看「{}」。当前项目请在启动页选择。", project.name);
            unsafe {
                if let Ok(detail) = GetDlgItem(self.hwnd, ID_PROJECT_DETAIL as i32) {
                    widgets::set_text(detail, &self.project_detail_for(&project));
                }
                if let Ok(status) = GetDlgItem(self.hwnd, ID_PROJECT_STATUS as i32) {
                    widgets::set_text(status, &self.status);
                }
            }
            self.invalidate_all();
        }
    }

    fn active_project(&self) -> &Project {
        if self.page == Page::Projects {
            self.project_preview.as_ref().unwrap_or(&self.project)
        } else {
            &self.project
        }
    }

    fn downloaded_projects(&self) -> Vec<Project> {
        let mut projects: Vec<Project> = self
            .catalog
            .projects
            .iter()
            .filter(|project| launch::find_runtime(project, &self.paths).is_some())
            .cloned()
            .collect();
        projects.sort_by(|left, right| left.name.to_lowercase().cmp(&right.name.to_lowercase()));
        projects
    }

    fn toggle_launch_project_menu(&mut self) {
        if self.launch_projects.is_empty() {
            return;
        }
        self.project_menu_open = !self.project_menu_open;
        self.reload_current_page();
    }

    fn select_launch_project(&mut self) {
        let list = widgets::child(self.hwnd, ID_LAUNCH_PROJECT_LIST);
        let index = widgets::list_index(list);
        self.project_menu_open = false;
        if index < 0 {
            self.reload_current_page();
            return;
        }
        let Some(project) = self.launch_projects.get(index as usize).cloned() else {
            self.reload_current_page();
            return;
        };
        if project.id == self.project.id {
            self.reload_current_page();
            return;
        }
        self.sync_launch();
        self.project = project.clone();
        self.state.project_id = project.id.clone();
        if !self.state.custom_arguments {
            self.state.arguments_template = project.adapter.arguments_template.clone();
        }
        self.project_preview = Some(project.clone());
        self.save_state(&format!("已切换到当前项目：{}。", project.name));
        self.reload_current_page();
    }

    fn open_project_repo(&self) {
        if let Some(url) = self.active_project().repo_url() {
            open_url(&url);
        } else {
            info_box(self.hwnd, "仓库", "这个项目没有公开仓库。");
        }
    }

    fn open_project_proof(&self) {
        let project = self.active_project();
        if !project.proof_url.is_empty() {
            open_url(&project.proof_url);
        } else {
            info_box(self.hwnd, "证据", "这个项目没有登记可打开的证据链接。");
        }
    }

    fn render_update(&mut self) {
        let title = widgets::label(
            self.hwnd, self.instance, "更新", 36, 82, 600, 34, self.fonts.title,
        );
        self.add(title);
        let subtitle = widgets::label(
            self.hwnd, self.instance, &format!("当前版本 {APP_VERSION}；只从正式 Rust 发布通道更新。"),
            36, 112, 1100, 24, self.fonts.ui,
        );
        self.add(subtitle);

        let current = widgets::label(
            self.hwnd,
            self.instance,
            &format!("VI Port Launcher {APP_VERSION}"),
            40,
            160,
            400,
            30,
            self.fonts.bold,
        );
        self.add(current);

        let check = widgets::button(
            self.hwnd, self.instance, "检查更新", 40, 204, 120, 32, ID_UPDATE_CHECK,
            self.fonts.ui,
        );
        self.add(check);
        let install = widgets::button(
            self.hwnd, self.instance, "下载并安装", 174, 204, 140, 32, ID_UPDATE_INSTALL,
            self.fonts.ui,
        );
        self.add(install);
        let releases = widgets::button(
            self.hwnd, self.instance, "打开 Releases", 328, 204, 140, 32, ID_UPDATE_RELEASES,
            self.fonts.ui,
        );
        self.add(releases);

        let notes_label = widgets::label(
            self.hwnd, self.instance, "更新信息", 40, 252, 200, 20, self.fonts.bold,
        );
        self.add(notes_label);
        let notes_text = self.update_text();
        let notes = self.field(
            &notes_text, 40, 274, 1100, 280, ID_UPDATE_NOTES, true, true,
        );
        self.add(notes);


    }

    fn update_text(&self) -> String {
        match &self.update_ui {
            UpdateUi::Idle => "尚未检查更新。".into(),
            UpdateUi::Checking => "正在检查 GitHub Releases…".into(),
            UpdateUi::Latest => "已是最新版本。".into(),
            UpdateUi::Available(info) => format!(
                "发现新版本：{}（{}）\r\n资产：{}\r\n大小：{:.1} MB\r\nSHA-256：{}\r\n\r\n{}",
                info.tag,
                info.version,
                info.asset_name,
                info.size as f64 / 1024.0 / 1024.0,
                if info.digest.is_empty() { "发布页未提供 digest，安装会被拒绝。" } else { info.digest.as_str() },
                info.notes
            ),
            UpdateUi::Downloading => "正在下载更新并校验 SHA-256…\r\n完成后会替换当前 exe 并重启。".into(),
            UpdateUi::Failed(error) => format!("更新失败：\r\n{error}"),
        }
    }

    fn render_diagnostics(&mut self) {
        let title = widgets::label(
            self.hwnd, self.instance, "诊断", 36, 82, 600, 34, self.fonts.title,
        );
        self.add(title);
        let subtitle = widgets::label(
            self.hwnd, self.instance, "收集便携目录、运行库、游戏本体、适配器和 PortWatch 状态；支持包不含游戏文件。",
            36, 112, 1100, 24, self.fonts.ui,
        );
        self.add(subtitle);

        let generate = widgets::button(
            self.hwnd, self.instance, "生成报告", 40, 154, 120, 32, ID_DIAG_GENERATE,
            self.fonts.ui,
        );
        self.add(generate);
        let export = widgets::button(
            self.hwnd, self.instance, "导出支持包", 174, 154, 130, 32, ID_DIAG_EXPORT,
            self.fonts.ui,
        );
        self.add(export);
        let data = widgets::button(
            self.hwnd, self.instance, "打开数据目录", 318, 154, 130, 32, ID_DIAG_DATA,
            self.fonts.ui,
        );
        self.add(data);
        let log = widgets::button(
            self.hwnd, self.instance, "打开日志目录", 462, 154, 130, 32, ID_DIAG_LOG,
            self.fonts.ui,
        );
        self.add(log);

        let report_label = widgets::label(
            self.hwnd, self.instance, "诊断报告", 40, 204, 200, 20, self.fonts.bold,
        );
        self.add(report_label);
        let empty = "点击「生成报告」开始收集诊断信息。".to_string();
        let report = self.field(
            &empty, 40, 226, 1100, 400, ID_DIAG_REPORT, true, true,
        );
        self.add(report);
    }

    fn render_logs(&mut self) {
        let title = widgets::label(
            self.hwnd, self.instance, "日志", 36, 82, 600, 34, self.fonts.title,
        );
        self.add(title);
        let subtitle = widgets::label(
            self.hwnd, self.instance, "扫描项目目录 logs 与启动器 log；只显示选中文件的末尾内容。",
            36, 112, 1100, 24, self.fonts.ui,
        );
        self.add(subtitle);

        let combo = widgets::combo(
            self.hwnd, self.instance, 40, 156, 720, 200, ID_LOGS_COMBO, self.fonts.ui,
        );
        self.add(combo);
        let refresh = widgets::button(
            self.hwnd, self.instance, "刷新", 776, 156, 90, 28, ID_LOGS_REFRESH, self.fonts.ui,
        );
        self.add(refresh);
        let open = widgets::button(
            self.hwnd, self.instance, "打开日志目录", 878, 156, 120, 28, ID_LOGS_OPEN, self.fonts.ui,
        );
        self.add(open);

        let content_label = widgets::label(
            self.hwnd, self.instance, "日志内容", 40, 204, 200, 20, self.fonts.bold,
        );
        self.add(content_label);
        let loading = "正在读取日志…".to_string();
        let text = self.field(
            &loading, 40, 226, 1100, 400, ID_LOGS_TEXT, true, true,
        );
        self.add(text);

        self.logs = scan_logs(self);
        for path in &self.logs {
            let name = path
                .file_name()
                .and_then(|name| name.to_str())
                .unwrap_or("日志文件");
            widgets::combo_add(combo, name);
        }
        if !self.logs.is_empty() {
            widgets::combo_select(combo, 0);
        }
        let initial = self
            .logs
            .first()
            .map(|path| log::read_tail(path, 512 * 1024))
            .unwrap_or_else(|| "没有找到日志文件。".into());
        widgets::set_text(text, &initial);
        unsafe {
            let _ = SendMessageW(
                text,
                0x00B1,
                WPARAM(0xFFFF),
                LPARAM(0xFFFF),
            );
            let _ = SendMessageW(text, 0x00B7, WPARAM(0), LPARAM(0));
        }
    }

    fn render_settings(&mut self) {
        let title = widgets::label(
            self.hwnd, self.instance, "设置", 36, 82, 600, 34, self.fonts.title,
        );
        self.add(title);
        let subtitle = widgets::label(
            self.hwnd,
            self.instance,
            "所有文件只保存在程序所在目录，不写 AppData、不写注册表。",
            36,
            112,
            1100,
            24,
            self.fonts.ui,
        );
        self.add(subtitle);

        let lines = [
            ("程序目录", self.paths.base.display().to_string(), 176),
            ("数据目录", self.paths.data.display().to_string(), 208),
            ("日志目录", self.paths.log.display().to_string(), 240),
            ("运行库根目录", self.paths.runtime.display().to_string(), 272),
            ("游戏目录", self.paths.games.display().to_string(), 304),
            (
                "当前运行库",
                self.paths.runtime_dir(&self.project.id).display().to_string(),
                336,
            ),
            (
                "当前游戏本体",
                self.paths.game_dir().join(launch::GAME_EXE_NAME).display().to_string(),
                368,
            ),
        ];
        for (label_text, value, y) in lines {
            let label = widgets::label(
                self.hwnd, self.instance, label_text, 40, y, 100, 20, self.fonts.ui,
            );
            self.add(label);
            let path = widgets::label(
                self.hwnd,
                self.instance,
                &shorten_path(&value, 72),
                148,
                y,
                980,
                20,
                self.fonts.ui,
            );
            self.add(path);
        }
        let note = widgets::label(
            self.hwnd,
            self.instance,
            "运行库按项目放 runtime\\<项目ID>；游戏本体所有项目共用 games\\game_scarlett_master.exe。",
            40,
            400,
            1080,
            20,
            self.fonts.ui,
        );
        self.add(note);

        let data = widgets::button(
            self.hwnd, self.instance, "打开数据目录", 40, 452, 130, 32, ID_SET_DATA,
            self.fonts.ui,
        );
        self.add(data);
        let runtime_dir = widgets::button(
            self.hwnd, self.instance, "打开运行库", 182, 452, 130, 32, ID_SET_RUNTIME,
            self.fonts.ui,
        );
        self.add(runtime_dir);
        let game_dir = widgets::button(
            self.hwnd, self.instance, "打开游戏目录", 324, 452, 130, 32, ID_SET_GAME,
            self.fonts.ui,
        );
        self.add(game_dir);
        let about = widgets::button(
            self.hwnd, self.instance, "关于", 466, 452, 100, 32, ID_SET_ABOUT,
            self.fonts.ui,
        );
        self.add(about);
        let download = widgets::button(
            self.hwnd,
            self.instance,
            if self.runtime_downloading { "正在下载…" } else { "下载 XMEM 运行库" },
            580,
            452,
            170,
            32,
            ID_SET_DOWNLOAD,
            self.fonts.ui,
        );
        if self.runtime_downloading {
            unsafe {
                let _ = EnableWindow(download, 0);
            }
        }
        self.add(download);
        let status = widgets::label_with_id(
            self.hwnd,
            self.instance,
            &self.status,
            40,
            500,
            1080,
            40,
            ID_SET_STATUS,
            self.fonts.ui,
        );
        self.add(status);
    }
}

impl App {
    fn handle(&mut self, hwnd: HWND, message: u32, wparam: WPARAM, lparam: LPARAM) -> LRESULT {
        match message {
            0x0113 => {
                if wparam.0 == TIMER_MOTION {
                    self.tick_motion();
                    return LRESULT(0);
                }
                unsafe { DefWindowProcW(hwnd, message, wparam, lparam) }
            }
            0x0006 => {
                if (wparam.0 & 0xFFFF) != 0 {
                    self.start_motion_timer();
                } else {
                    self.stop_motion_timer();
                    self.hover_target = 0;
                    self.row_hover_target = -1;
                    self.tick_motion();
                }
                LRESULT(0)
            }
            WM_PAINT_MSG => {
                self.paint();
                LRESULT(0)
            }
            WM_COMMAND_MSG => {
                let id = (wparam.0 & 0xFFFF) as u16;
                let code = ((wparam.0 >> 16) & 0xFFFF) as u16;
                self.command(id, code);
                LRESULT(0)
            }
            WM_APP_CATALOG => {
                self.poll_catalog();
                LRESULT(0)
            }
            WM_APP_UPDATE => {
                self.poll_update();
                LRESULT(0)
            }
            WM_CLOSE_MSG => {
                unsafe {
                    let _ = PostMessageW(hwnd, WM_APP_CLOSE, WPARAM(0), LPARAM(0));
                }
                LRESULT(0)
            }
            0x0112 => {
                if (wparam.0 & 0xFFF0) == 0xF060 {
                    unsafe {
                        let _ = PostMessageW(hwnd, WM_APP_CLOSE, WPARAM(0), LPARAM(0));
                    }
                    LRESULT(0)
                } else {
                    unsafe { DefWindowProcW(hwnd, message, wparam, lparam) }
                }
            }
            _ => unsafe { DefWindowProcW(hwnd, message, wparam, lparam) },
        }
    }

    fn paint(&self) {
        unsafe {
            let mut paint = PAINTSTRUCT::default();
            let hdc = BeginPaint(self.hwnd, &mut paint);
            let mut client = windows::Win32::Foundation::RECT::default();
            let _ = GetClientRect(self.hwnd, &mut client);
            let mem = drawing_buffer(hdc, client.right.max(1), client.bottom.max(1));
            FillRect(mem, &client, self.bg_brush);
            self.paint_cards(mem);
            self.paint_group_titles(mem);
            self.paint_fields(mem);
            self.paint_scrollbars(mem);
            self.paint_header(mem, &client);
            self.paint_page_heading(mem, &client);
            self.paint_footer(mem, &client);
            let _ = BitBlt(
                hdc,
                0,
                0,
                client.right,
                client.bottom,
                mem,
                0,
                0,
                SRCCOPY,
            );
            let _ = EndPaint(self.hwnd, &paint);
        }
    }

    fn card_rects(&self) -> &'static [(i32, i32, i32, i32)] {
        match self.page {
            Page::Launch => &[(24, 210, 1132, 126), (24, 366, 1132, 286)],
            Page::Projects => &[(22, 188, 744, 394), (778, 188, 380, 394)],
            Page::Update => &[(24, 146, 1132, 420)],
            Page::Diagnostics => &[(24, 196, 1132, 440)],
            Page::Logs => &[(24, 196, 1132, 440)],
            Page::Settings => &[(24, 158, 1132, 280)],
        }
    }

    fn paint_scrollbars(&self, hdc: HDC) {
        if self.page != Page::Projects {
            return;
        }
        unsafe {
            if let Ok(list) = GetDlgItem(self.hwnd, ID_PROJECT_LIST as i32) {
                let count = SendMessageW(list, 0x018B, WPARAM(0), LPARAM(0)).0 as i32;
                let top = SendMessageW(list, 0x018E, WPARAM(0), LPARAM(0)).0 as i32;
                paint_slim_scrollbar(
                    hdc,
                    754,
                    224,
                    count,
                    10,
                    top,
                );
            }
            if let Ok(detail) = GetDlgItem(self.hwnd, ID_PROJECT_DETAIL as i32) {
                let lines = SendMessageW(detail, 0x00BA, WPARAM(0), LPARAM(0)).0 as i32;
                let first = SendMessageW(detail, 0x00CE, WPARAM(0), LPARAM(0)).0 as i32;
                paint_slim_scrollbar(
                    hdc,
                    1140,
                    224,
                    lines,
                    15,
                    first,
                );
            }
        }
    }

    fn paint_group_titles(&self, hdc: HDC) {
        if self.page != Page::Launch {
            return;
        }
        unsafe {
            SetBkMode(hdc, TRANSPARENT);
            SelectObject(hdc, HGDIOBJ(self.fonts.bold.0));
            SetTextColor(hdc, COLORREF(COLOR_TEXT));
            draw_text(hdc, widgets::px(34), widgets::px(180), "运行库与游戏");
            draw_text(hdc, widgets::px(34), widgets::px(346), "启动参数");
        }
    }

    fn paint_cards(&self, hdc: HDC) {
        unsafe {
        let cards = self.card_rects();
        let reveal = MOTION_PAINT.with(|slot| slot.get()).page_reveal.clamp(0.0, 1.0);
        let card_border = blend_color(COLOR_ACCENT_SOFT, COLOR_BORDER, reveal);
        for (x, y, width, height) in cards {
            let outer = windows::Win32::Foundation::RECT {
                left: widgets::px(*x - 2),
                top: widgets::px(*y + 7),
                right: widgets::px(*x + *width + 2),
                bottom: widgets::px(*y + *height + 6),
            };
            fill_round_rect(hdc, &outer, COLOR_SHADOW, COLOR_SHADOW, widgets::px(25));
            let inner = windows::Win32::Foundation::RECT {
                left: widgets::px(*x + 1),
                top: widgets::px(*y + 4),
                right: widgets::px(*x + *width - 1),
                bottom: widgets::px(*y + *height + 3),
            };
            fill_round_rect(hdc, &inner, COLOR_SHADOW_DEEP, COLOR_SHADOW_DEEP, widgets::px(23));
            let card = windows::Win32::Foundation::RECT {
                left: widgets::px(*x),
                top: widgets::px(*y),
                right: widgets::px(*x + *width),
                bottom: widgets::px(*y + *height),
            };
            fill_round_rect(hdc, &card, COLOR_CARD, card_border, widgets::px(22));
        }
        }
    }

    fn paint_fields(&self, hdc: HDC) {
        unsafe {
            for (id, x, y, width, height) in &self.field_rects {
                let rect = windows::Win32::Foundation::RECT {
                    left: widgets::px(*x),
                    top: widgets::px(*y),
                    right: widgets::px(*x + *width),
                    bottom: widgets::px(*y + *height),
                };
                let focused = self.focused_field == Some(*id);
                if focused {
                    let glow = windows::Win32::Foundation::RECT {
                        left: rect.left - widgets::px(1),
                        top: rect.top - widgets::px(1),
                        right: rect.right + widgets::px(1),
                        bottom: rect.bottom + widgets::px(1),
                    };
                    fill_round_rect(
                        hdc,
                        &glow,
                        COLOR_ACCENT_SOFT,
                        COLOR_ACCENT_SOFT,
                        widgets::px(11),
                    );
                }
                let border = if focused { COLOR_ACCENT } else { COLOR_FIELD_BORDER };
                fill_round_rect(hdc, &rect, COLOR_FIELD, border, widgets::px(10));
            }
        }
    }

    fn paint_header(&self, hdc: HDC, client: &windows::Win32::Foundation::RECT) {
        unsafe {
            let header = windows::Win32::Foundation::RECT {
                left: 0,
                top: 0,
                right: client.right,
                bottom: widgets::px(64),
            };
            FillRect(hdc, &header, self.header_brush);
            SetBkMode(hdc, TRANSPARENT);
            SelectObject(hdc, HGDIOBJ(self.fonts.title.0));
            SetTextColor(hdc, COLORREF(COLOR_LIGHT));
            draw_text(hdc, widgets::px(24), widgets::px(10), "Vi Port");
            let brand_width = text_width(hdc, "Vi Port ");
            SetTextColor(hdc, COLORREF(COLOR_ACCENT_LIGHT));
            draw_text(hdc, widgets::px(24) + brand_width, widgets::px(10), "Launcher");

            SelectObject(hdc, HGDIOBJ(self.fonts.ui.0));
            SetTextColor(hdc, COLORREF(COLOR_NAV_IDLE));
            draw_text(hdc, widgets::px(26), widgets::px(42), "PortWatch Edition");

            let mut cursor = POINT::default();
            let _ = GetCursorPos(&mut cursor);
            let _ = ScreenToClient(self.hwnd, &mut cursor);
            let caption_hover = if cursor.x >= 0
                && cursor.x < client.right
                && cursor.y >= 0
                && cursor.y < client.bottom
            {
                caption_hit(self.hwnd, cursor.x, cursor.y)
            } else {
                0
            };
            for (offset, icon, hot) in [
                (widgets::px(92), 1u8, 1u8),
                (widgets::px(46), 2u8, 2u8),
                (widgets::px(0), 3u8, 3u8),
            ] {
                let rect = windows::Win32::Foundation::RECT {
                    left: client.right - offset - widgets::px(46),
                    top: widgets::px(6),
                    right: client.right - offset,
                    bottom: widgets::px(40),
                };
                if caption_hover == hot {
                    let bg = if hot == 3 {
                        blend_color(COLOR_HEADER, 0x1C2BC4, 0.82)
                    } else {
                        blend_color(COLOR_HEADER, 0xFFFFFF, 0.10)
                    };
                    fill_round_rect(hdc, &rect, bg, bg, widgets::px(9));
                }
                draw_caption_icon(hdc, &rect, icon);
            }

            let soft_edge = windows::Win32::Foundation::RECT {
                left: 0,
                top: widgets::px(63),
                right: client.right,
                bottom: widgets::px(64),
            };
            fill_rect_color(hdc, &soft_edge, COLOR_CHIP_BORDER);
        }
    }

    fn paint_page_heading(&self, hdc: HDC, client: &windows::Win32::Foundation::RECT) {
        unsafe {
            let reveal = MOTION_PAINT.with(|slot| slot.get()).page_reveal.clamp(0.0, 1.0);
            let height = (widgets::px(24) as f32 * reveal).round() as i32;
            let bar = windows::Win32::Foundation::RECT {
                left: widgets::px(24),
                top: widgets::px(112) - height,
                right: widgets::px(30),
                bottom: widgets::px(112),
            };
            fill_round_rect(
                hdc,
                &bar,
                COLOR_ACCENT,
                COLOR_ACCENT,
                widgets::px(3),
            );
            let full_width = client.right - widgets::px(24) - widgets::px(36);
            let width = (full_width as f32 * reveal).round() as i32;
            if width > 0 {
                let line = windows::Win32::Foundation::RECT {
                    left: widgets::px(36),
                    top: widgets::px(134),
                    right: widgets::px(36) + width,
                    bottom: widgets::px(135),
                };
                fill_round_rect(
                    hdc,
                    &line,
                    COLOR_BORDER,
                    COLOR_BORDER,
                    widgets::px(1),
                );
            }
        }
    }

    fn paint_footer(&self, hdc: HDC, client: &windows::Win32::Foundation::RECT) {
        unsafe {
            let top = client.bottom - widgets::px(32);
            let bar = windows::Win32::Foundation::RECT {
                left: 0,
                top,
                right: client.right,
                bottom: client.bottom,
            };
            FillRect(hdc, &bar, self.card_brush);
            let line = windows::Win32::Foundation::RECT {
                left: 0,
                top,
                right: client.right,
                bottom: top + widgets::px(2),
            };
            FillRect(hdc, &line, self.shadow_brush);

            let warn = self.status.contains("失败")
                || self.status.contains("错误")
                || self.status.contains("未找到")
                || self.status.contains("不存在")
                || self.status.contains("无法");
            let dot_ring = windows::Win32::Foundation::RECT {
                left: widgets::px(16),
                top: top + widgets::px(11),
                right: widgets::px(28),
                bottom: top + widgets::px(23),
            };
            fill_ellipse(hdc, &dot_ring, COLOR_ACCENT_SOFT);
            let dot = windows::Win32::Foundation::RECT {
                left: widgets::px(19),
                top: top + widgets::px(14),
                right: widgets::px(25),
                bottom: top + widgets::px(20),
            };
            fill_ellipse(hdc, &dot, if warn { COLOR_WARN } else { COLOR_ACCENT });

            SelectObject(hdc, HGDIOBJ(self.fonts.ui.0));
            SetTextColor(hdc, COLORREF(COLOR_MUTED));
            let text_rect = windows::Win32::Foundation::RECT {
                left: widgets::px(32),
                top: top + widgets::px(3),
                right: client.right - widgets::px(100),
                bottom: client.bottom - widgets::px(3),
            };
            draw_text_left_center(
                hdc,
                &text_rect,
                &truncate(&self.status, 150),
                self.fonts.ui,
            );

            SelectObject(hdc, HGDIOBJ(self.fonts.mono.0));
            SetTextColor(hdc, COLORREF(COLOR_MUTED));
            let version = format!("v{APP_VERSION}");
            let width = text_width(hdc, &version);
            let y = top + ((widgets::px(32) - text_size(hdc, &version).cy) / 2).max(1);
            draw_text(hdc, client.right - widgets::px(18) - width, y, &version);
        }
    }

    fn command(&mut self, id: u16, code: u16) {
        log::info(&format!("WM_COMMAND id={id} code={code}"));
        if code == 0x0100 {
            self.focused_field = Some(id);
            unsafe {
                let _ = InvalidateRect(self.hwnd, None, true);
            }
            return;
        }
        if code == 0x0200 {
            if self.focused_field == Some(id) {
                self.focused_field = None;
                unsafe {
                    let _ = InvalidateRect(self.hwnd, None, true);
                }
            }
            return;
        }
        if id == ID_NAV_BASE && code == 0 {
            let (nav_id, _) = self.hit_test_hover();
            if (ID_NAV_BASE..ID_NAV_BASE + NAV_LABELS.len() as u16).contains(&nav_id) {
                let index = nav_id - ID_NAV_BASE;
                log::info(&format!("navigate to {}", index));
                self.navigate(Page::from_index(index));
            }
            return;
        }

        match self.page {
            Page::Launch => self.command_launch(id, code),
            Page::Projects => self.command_projects(id, code),
            Page::Update => self.command_update(id),
            Page::Diagnostics => self.command_diagnostics(id),
            Page::Logs => self.command_logs(id, code),
            Page::Settings => self.command_settings(id),
        }
    }

    fn command_launch(&mut self, id: u16, code: u16) {
        match id {
            ID_LAUNCH_PROJECT => self.toggle_launch_project_menu(),
            ID_LAUNCH_PROJECT_LIST if code == 1 => self.select_launch_project(),
            ID_TEMPLATE_RESET => {
                widgets::set_text(
                    widgets::child(self.hwnd, ID_TEMPLATE_EDIT),
                    &self.project.adapter.arguments_template,
                );
                self.state.custom_arguments = false;
                self.status = "已套用当前项目的内置模板。".into();
            }
            ID_LAUNCH_BUTTON => self.launch_now(),
            ID_SAVE_BUTTON => {
                self.sync_launch();
                self.save_state("配置已保存。");
                self.refresh_checks();
            }
            ID_CHECK_BUTTON => self.refresh_checks(),
            ID_RUNTIME_DOWNLOAD => self.start_runtime_download(),
            ID_OPEN_DATA_BUTTON => open_path(self.hwnd, &self.paths.data),
            _ => {}
        }
    }

    fn command_projects(&mut self, id: u16, code: u16) {
        match id {
            ID_PROJECT_SEARCH if code == 0x0300 => {
                self.search = widgets::get_text(widgets::child(self.hwnd, ID_PROJECT_SEARCH));
                self.fill_project_list();
            }
            id if code == 0 && PROJECT_FILTER_IDS.contains(&id) => {
                if let Some(index) = PROJECT_FILTER_IDS.iter().position(|candidate| *candidate == id) {
                    self.filter = index;
                    FILTER_PAINT.with(|slot| slot.set(index));
                    self.fill_project_list();
                    for button in PROJECT_FILTER_IDS {
                        unsafe {
                            if let Ok(hwnd) = GetDlgItem(self.hwnd, button as i32) {
                                let _ = InvalidateRect(hwnd, None, false);
                            }
                        }
                    }
                }
            }
            ID_PROJECT_REFRESH => {
                self.start_catalog_refresh();
                self.status = "正在后台刷新 PortWatch 数据…".into();
            }
            ID_PROJECT_LIST if code == 1 || code == 2 => self.select_project_preview(),
            ID_PROJECT_REPO => self.open_project_repo(),
            ID_PROJECT_PROOF => self.open_project_proof(),
            ID_PROJECT_DOWNLOAD => self.start_project_download(),
            ID_PROJECT_CHECK => self.start_project_check(),
            _ => {}
        }
    }

    fn command_update(&mut self, id: u16) {
        match id {
            ID_UPDATE_CHECK => self.check_update(),
            ID_UPDATE_INSTALL => {
                if let UpdateUi::Available(info) = self.update_ui.clone() {
                    self.start_install(info);
                } else {
                    info_box(self.hwnd, "更新", "请先检查更新，并确认有可用版本。");
                }
            }
            ID_UPDATE_RELEASES => {
                open_url("https://github.com/Dremous/VIctoryLauncher/releases");
            }
            _ => {}
        }
    }

    fn command_diagnostics(&mut self, id: u16) {
        match id {
            ID_DIAG_GENERATE => self.generate_report(),
            ID_DIAG_EXPORT => self.export_support(),
            ID_DIAG_DATA => open_path(self.hwnd, &self.paths.data),
            ID_DIAG_LOG => open_path(self.hwnd, &self.paths.log),
            _ => {}
        }
    }

    fn command_logs(&mut self, id: u16, code: u16) {
        match id {
            ID_LOGS_COMBO if code == 1 => self.show_selected_log(),
            ID_LOGS_REFRESH => {
                self.navigate(Page::Logs);
            }
            ID_LOGS_OPEN => {
                let game_logs = self.paths.game_dir().join("logs");
                let dir = if game_logs.is_dir() {
                    game_logs
                } else {
                    self.paths.log.clone()
                };
                open_path(self.hwnd, &dir);
            }
            _ => {}
        }
    }

    fn command_settings(&mut self, id: u16) {
        match id {
            ID_SET_DATA => open_path(self.hwnd, &self.paths.data),
            ID_SET_RUNTIME => open_path(self.hwnd, &self.paths.runtime_dir(&self.project.id)),
            ID_SET_GAME => open_path(self.hwnd, &self.paths.game_dir()),
            ID_SET_DOWNLOAD => self.start_runtime_download(),
            ID_SET_ABOUT => about_box(self.hwnd),
            _ => {}
        }
    }

    fn launch_now(&mut self) {
        self.sync_launch();
        if let Err(error) = self.state.save(&self.paths.state_file()) {
            self.status = error.clone();
            error_box(self.hwnd, "启动", &error);
            return;
        }
        match launch::start(&self.state, &self.project, &self.paths) {
            Ok(child) => {
                self.status = format!("已启动：PID {}", child.id());
                widgets::set_text(widgets::child(self.hwnd, ID_LAUNCH_STATUS), &self.status);
            }
            Err(error) => {
                self.status = error.clone();
                widgets::set_text(widgets::child(self.hwnd, ID_LAUNCH_STATUS), &error);
                error_box(self.hwnd, "启动失败", &error);
            }
        }
    }

    fn generate_report(&mut self) {
        self.status = "正在生成诊断报告…".into();
        let report = diagnostics::build_report(
            &self.state,
            &self.project,
            &self.catalog,
            &self.paths,
            &self.catalog_error,
        );
        widgets::set_text(widgets::child(self.hwnd, ID_DIAG_REPORT), &report);
        self.status = "诊断报告已生成。".into();
        log::info("诊断报告已生成");
        widgets::set_text(widgets::child(self.hwnd, ID_DIAG_STATUS), &self.status);
    }

    fn export_support(&mut self) {
        let report = diagnostics::build_report(
            &self.state,
            &self.project,
            &self.catalog,
            &self.paths,
            &self.catalog_error,
        );
        match diagnostics::export_support(
            &self.state,
            &self.project,
            &self.catalog,
            &self.paths,
            &report,
            &self.catalog_error,
        ) {
            Ok(path) => {
                self.status = format!("支持包已导出：{}", path.display());
                log::info(&self.status);
                widgets::set_text(widgets::child(self.hwnd, ID_DIAG_STATUS), &self.status);
                open_path(self.hwnd, path.parent().unwrap_or(&self.paths.data));
            }
            Err(error) => {
                self.status = error.clone();
                widgets::set_text(widgets::child(self.hwnd, ID_DIAG_STATUS), &error);
                error_box(self.hwnd, "导出失败", &error);
            }
        }
    }

    fn show_selected_log(&mut self) {
        let combo = widgets::child(self.hwnd, ID_LOGS_COMBO);
        let index = widgets::combo_index(combo);
        if index < 0 {
            return;
        }
        if let Some(path) = self.logs.get(index as usize) {
            let text = log::read_tail(path, 512 * 1024);
            widgets::set_text(widgets::child(self.hwnd, ID_LOGS_TEXT), &text);
            self.status = format!("已加载：{}", path.display());
            widgets::set_text(widgets::child(self.hwnd, ID_LOGS_STATUS), &self.status);
        }
    }
}

fn scan_logs(app: &App) -> Vec<PathBuf> {
    let mut files = Vec::new();
    let mut roots = vec![app.paths.log.clone()];
    roots.push(app.paths.game_dir().join("logs"));
    for root in roots {
        if let Ok(entries) = std::fs::read_dir(&root) {
            let mut found: Vec<PathBuf> = entries
                .flatten()
                .map(|entry| entry.path())
                .filter(|path| path.is_file())
                .filter(|path| {
                    path.extension()
                        .and_then(|ext| ext.to_str())
                        .is_some_and(|ext| matches!(ext.to_lowercase().as_str(), "log" | "txt"))
                })
                .collect();
            found.sort();
            files.extend(found);
        }
    }
    if app.paths.launcher_log().is_file() && !files.contains(&app.paths.launcher_log()) {
        files.insert(0, app.paths.launcher_log());
    }
    files.sort();
    files.dedup();
    files.reverse();
    files
}

fn shorten_path(text: &str, limit: usize) -> String {
    if text.chars().count() <= limit {
        return text.to_owned();
    }
    let head = limit / 2;
    let tail = limit.saturating_sub(head + 1);
    let prefix: String = text.chars().take(head).collect();
    let suffix: String = text
        .chars()
        .rev()
        .take(tail)
        .collect::<Vec<_>>()
        .into_iter()
        .rev()
        .collect();
    format!("{prefix}…{suffix}")
}

fn truncate(text: &str, limit: usize) -> String {
    if text.chars().count() <= limit {
        return text.to_owned();
    }
    let mut value: String = text.chars().take(limit.saturating_sub(1)).collect();
    value.push('…');
    value
}

fn units(text: &str) -> Vec<u16> {
    text.encode_utf16().collect()
}

unsafe fn draw_text(hdc: windows::Win32::Graphics::Gdi::HDC, x: i32, y: i32, text: &str) {
    let buffer = units(text);
    if !buffer.is_empty() {
        let _ = TextOutW(hdc, x, y, &buffer);
    }
}

unsafe fn text_size(hdc: windows::Win32::Graphics::Gdi::HDC, text: &str) -> windows::Win32::Foundation::SIZE {
    let buffer = units(text);
    let mut size = windows::Win32::Foundation::SIZE::default();
    let _ = GetTextExtentPoint32W(hdc, &buffer, &mut size);
    size
}

unsafe fn text_width(hdc: windows::Win32::Graphics::Gdi::HDC, text: &str) -> i32 {
    text_size(hdc, text).cx
}

unsafe fn draw_text_center(
    hdc: windows::Win32::Graphics::Gdi::HDC,
    rect: &windows::Win32::Foundation::RECT,
    text: &str,
    font: HFONT,
) {
    SelectObject(hdc, HGDIOBJ(font.0));
    let size = text_size(hdc, text);
    let x = rect.left + ((rect.right - rect.left - size.cx) / 2).max(4);
    let y = rect.top + ((rect.bottom - rect.top - size.cy) / 2).max(2);
    draw_text(hdc, x, y, text);
}

unsafe fn draw_text_left_center(
    hdc: windows::Win32::Graphics::Gdi::HDC,
    rect: &windows::Win32::Foundation::RECT,
    text: &str,
    font: HFONT,
) {
    SelectObject(hdc, HGDIOBJ(font.0));
    let size = text_size(hdc, text);
    let y = rect.top + ((rect.bottom - rect.top - size.cy) / 2).max(1);
    draw_text(hdc, rect.left, y, text);
}

unsafe fn draw_caption_icon(
    hdc: windows::Win32::Graphics::Gdi::HDC,
    rect: &windows::Win32::Foundation::RECT,
    icon: u8,
) {
    let cx = (rect.left + rect.right) / 2;
    let cy = (rect.top + rect.bottom) / 2;
    let reach = widgets::px(5).max(4);
    let thickness = widgets::px(1).max(1);
    let pen = CreatePen(PS_SOLID, thickness, COLORREF(COLOR_LIGHT));
    let previous = SelectObject(hdc, HGDIOBJ(pen.0));
    match icon {
        1 => {
            let _ = MoveToEx(hdc, cx - reach, cy, None);
            let _ = LineTo(hdc, cx + reach, cy);
        }
        2 => {
            let _ = MoveToEx(hdc, cx - reach, cy - reach, None);
            let _ = LineTo(hdc, cx + reach, cy - reach);
            let _ = LineTo(hdc, cx + reach, cy + reach);
            let _ = LineTo(hdc, cx - reach, cy + reach);
            let _ = LineTo(hdc, cx - reach, cy - reach);
        }
        _ => {
            let _ = MoveToEx(hdc, cx - reach, cy - reach, None);
            let _ = LineTo(hdc, cx + reach, cy + reach);
            let _ = MoveToEx(hdc, cx + reach, cy - reach, None);
            let _ = LineTo(hdc, cx - reach, cy + reach);
        }
    }
    SelectObject(hdc, previous);
    let _ = DeleteObject(HGDIOBJ(pen.0));
}

unsafe fn cached_brush(color: u32) -> HBRUSH {
    GDI_CACHE.with(|cell| {
        let mut cache = cell.borrow_mut();
        if let Some(value) = cache.brushes.get(&color) {
            return HBRUSH(*value as *mut c_void);
        }
        let brush = CreateSolidBrush(COLORREF(color));
        cache.brushes.insert(color, brush.0 as isize);
        brush
    })
}

unsafe fn cached_pen(color: u32) -> HPEN {
    GDI_CACHE.with(|cell| {
        let mut cache = cell.borrow_mut();
        if let Some(value) = cache.pens.get(&color) {
            return HPEN(*value as *mut c_void);
        }
        let pen = CreatePen(PS_SOLID, 1, COLORREF(color));
        cache.pens.insert(color, pen.0 as isize);
        pen
    })
}

unsafe fn drawing_buffer(hdc: HDC, width: i32, height: i32) -> HDC {
    BACKBUFFER.with(|cell| {
        let mut slot = cell.borrow_mut();
        let replace = match slot.as_ref() {
            Some(buffer) => buffer.width != width || buffer.height != height,
            None => true,
        };
        if replace {
            if let Some(old) = slot.take() {
                let _ = SelectObject(old.dc, old.old_bitmap);
                let _ = DeleteObject(HGDIOBJ(old.bitmap.0));
                let _ = DeleteDC(old.dc);
            }
            let dc = CreateCompatibleDC(hdc);
            let bitmap = CreateCompatibleBitmap(hdc, width, height);
            let old_bitmap = SelectObject(dc, HGDIOBJ(bitmap.0));
            *slot = Some(BackBuffer {
                dc,
                bitmap,
                old_bitmap,
                width,
                height,
            });
        }
        slot.as_ref().map(|buffer| buffer.dc).unwrap_or(hdc)
    })
}

unsafe fn fill_rect_color(
    hdc: windows::Win32::Graphics::Gdi::HDC,
    rect: &windows::Win32::Foundation::RECT,
    color: u32,
) {
    let brush = cached_brush(color);
    let _ = FillRect(hdc, rect, brush);
}

unsafe fn fill_ellipse(
    hdc: windows::Win32::Graphics::Gdi::HDC,
    rect: &windows::Win32::Foundation::RECT,
    color: u32,
) {
    let brush = cached_brush(color);
    let pen = cached_pen(color);
    let old_brush = SelectObject(hdc, HGDIOBJ(brush.0));
    let old_pen = SelectObject(hdc, HGDIOBJ(pen.0));
    let _ = Ellipse(hdc, rect.left, rect.top, rect.right, rect.bottom);
    SelectObject(hdc, old_brush);
    SelectObject(hdc, old_pen);
}

unsafe fn fill_round_rect(
    hdc: windows::Win32::Graphics::Gdi::HDC,
    rect: &windows::Win32::Foundation::RECT,
    fill: u32,
    border: u32,
    radius: i32,
) {
    let brush = cached_brush(fill);
    let pen = cached_pen(border);
    let old_brush = SelectObject(hdc, HGDIOBJ(brush.0));
    let old_pen = SelectObject(hdc, HGDIOBJ(pen.0));
    let _ = RoundRect(
        hdc,
        rect.left,
        rect.top,
        rect.right,
        rect.bottom,
        radius,
        radius,
    );
    SelectObject(hdc, old_brush);
    SelectObject(hdc, old_pen);
}

fn open_path(hwnd: HWND, path: &Path) {
    let target = path.to_string_lossy().to_string();
    open_shell(hwnd, &target);
}

fn open_url(url: &str) {
    open_shell(null_hwnd(), url);
}

fn open_shell(hwnd: HWND, target: &str) {
    let verb = wide("open");
    let file = wide(target);
    unsafe {
        let result = ShellExecuteW(
            hwnd,
            PCWSTR(verb.as_ptr()),
            PCWSTR(file.as_ptr()),
            PCWSTR(std::ptr::null()),
            PCWSTR(std::ptr::null()),
            SW_SHOWNORMAL,
        );
        if result.0 as isize <= 32 {
            log::warn(&format!("ShellExecute 打开失败：{target}"));
        }
    }
}

fn info_box(hwnd: HWND, title: &str, text: &str) {
    let title = wide(title);
    let text = wide(text);
    unsafe {
        MessageBoxW(
            hwnd,
            PCWSTR(text.as_ptr()),
            PCWSTR(title.as_ptr()),
            MESSAGEBOX_STYLE(MB_OK.0 | MB_ICONINFORMATION.0),
        );
    }
}

fn error_box(hwnd: HWND, title: &str, text: &str) {
    let title = wide(title);
    let text = wide(text);
    unsafe {
        MessageBoxW(
            hwnd,
            PCWSTR(text.as_ptr()),
            PCWSTR(title.as_ptr()),
            MESSAGEBOX_STYLE(MB_OK.0 | MB_ICONERROR.0),
        );
    }
}

fn about_box(hwnd: HWND) {
    let text = format!(
        "VI Port Launcher {APP_VERSION}\r\nPortWatch 原生 Win32 重构版\r\n\r\n仓库：https://github.com/Dremous/VIctoryLauncher\r\nPortWatch：https://portwatch-vi.xyz\r\n\r\n数据便携存放，不写 AppData、不写注册表。"
    );
    info_box(hwnd, "关于", &text);
}

fn apply_dark_frame(hwnd: HWND) {
    unsafe {
        let dark = 1u32;
        let _ = DwmSetWindowAttribute(hwnd.0, 20, &dark as *const u32 as *const c_void, 4);
        let corner = 2u32;
        let _ = DwmSetWindowAttribute(hwnd.0, 33, &corner as *const u32 as *const c_void, 4);
        let caption = COLOR_HEADER;
        let text = COLOR_LIGHT;
        let border = COLOR_HEADER;
        let _ = DwmSetWindowAttribute(
            hwnd.0,
            35,
            &caption as *const u32 as *const c_void,
            4,
        );
        let _ = DwmSetWindowAttribute(hwnd.0, 36, &text as *const u32 as *const c_void, 4);
        let _ = DwmSetWindowAttribute(hwnd.0, 34, &border as *const u32 as *const c_void, 4);
    }
}

pub fn run() {
    crate::core::log::install_crash_handlers();
    unsafe {
        let _ = SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        let instance = GetModuleHandleW(PCWSTR(std::ptr::null()))
            .map(|module| HINSTANCE(module.0))
            .unwrap_or(HINSTANCE(std::ptr::null_mut()));
        let scale = initial_scale();
        widgets::set_scale(scale);
        let class_name = wide("VIPortLauncherRust");
        let window_title = wide("VI Port Launcher");
        let class_brush = CreateSolidBrush(COLORREF(COLOR_BG));
        let window_class = WNDCLASSEXW {
            cbSize: std::mem::size_of::<WNDCLASSEXW>() as u32,
            style: WNDCLASS_STYLES(0x0001 | 0x0002 | 0x0200),
            lpfnWndProc: Some(wnd_proc),
            hInstance: instance,
            hbrBackground: class_brush,
            lpszClassName: PCWSTR(class_name.as_ptr()),
            ..WNDCLASSEXW::default()
        };
        if RegisterClassExW(&window_class) == 0 {
            error_box(null_hwnd(), "启动失败", "无法注册 Win32 窗口类。");
            return;
        }
        widgets::set_scale(initial_scale());
        let screen_w = GetSystemMetrics(SM_CXSCREEN);
        let screen_h = GetSystemMetrics(SM_CYSCREEN);
        let window_w = widgets::px(1180);
        let window_h = widgets::px(820);
        let small_screen = screen_h < 900;
        let x = if small_screen {
            ((screen_w - window_w) / 2).max(0)
        } else {
            0x8000_0000u32 as i32
        };
        let y = if small_screen {
            0
        } else {
            0x8000_0000u32 as i32
        };
        let hwnd = CreateWindowExW(
            WINDOW_EX_STYLE(0x0204_0000),
            PCWSTR(class_name.as_ptr()),
            PCWSTR(window_title.as_ptr()),
            WINDOW_STYLE(0x9607_0000),
            x,
            y,
            window_w,
            window_h,
            null_hwnd(),
            HMENU(std::ptr::null_mut()),
            instance,
            None,
        );
        let hwnd = match hwnd {
            Ok(hwnd) => hwnd,
            Err(error) => {
                error_box(null_hwnd(), "启动失败", &format!("无法创建窗口：{error}"));
                return;
            }
        };
        apply_dark_frame(hwnd);
        let _ = ShowWindow(hwnd, SW_SHOW);
        let _ = SetForegroundWindow(hwnd);
        let _ = UpdateWindow(hwnd);

        let mut message = MSG::default();
        while GetMessageW(&mut message, null_hwnd(), 0, 0).as_bool() {
            let _ = TranslateMessage(&message);
            let _ = DispatchMessageW(&message);
        }
    }
}

struct BackBuffer {
    dc: HDC,
    bitmap: HBITMAP,
    old_bitmap: HGDIOBJ,
    width: i32,
    height: i32,
}

#[derive(Default)]
struct GdiCache {
    brushes: HashMap<u32, isize>,
    pens: HashMap<u32, isize>,
}

thread_local! {
    static APP: RefCell<Option<App>> = RefCell::new(None);
    static BACKBUFFER: RefCell<Option<BackBuffer>> = RefCell::new(None);
    static GDI_CACHE: RefCell<GdiCache> = RefCell::new(GdiCache::default());
    static NAV_PAINT: Cell<Option<NavPaint>> = Cell::new(None);
    static THEME_PAINT: Cell<Option<ThemePaint>> = Cell::new(None);
    static MOTION_PAINT: Cell<MotionPaint> = const { Cell::new(MotionPaint::initial(0, 0)) };
    static FILTER_PAINT: Cell<usize> = const { Cell::new(0) };
    static LIST_TOP: Cell<i32> = const { Cell::new(0) };
    static DETAIL_TOP: Cell<i32> = const { Cell::new(0) };
    static CARD_RECTS: RefCell<Vec<(i32, i32, i32, i32)>> = const { RefCell::new(Vec::new()) };
}

unsafe fn paint_slim_scrollbar(
    hdc: HDC,
    x: i32,
    top: i32,
    total: i32,
    visible: i32,
    first: i32,
) {
    if total <= visible || visible <= 0 {
        return;
    }
    let track = windows::Win32::Foundation::RECT {
        left: widgets::px(x),
        top: widgets::px(top),
        right: widgets::px(x + 6),
        bottom: widgets::px(top + 350),
    };
    fill_round_rect(hdc, &track, COLOR_BORDER, COLOR_BORDER, widgets::px(3));
    let track_height = track.bottom - track.top;
    let thumb_height = (track_height * visible / total).max(widgets::px(28));
    let max_first = (total - visible).max(1);
    let travel = (track_height - thumb_height).max(0);
    let thumb_top = track.top + travel * first.max(0) / max_first;
    let thumb = windows::Win32::Foundation::RECT {
        left: track.left,
        top: thumb_top,
        right: track.right,
        bottom: thumb_top + thumb_height,
    };
    fill_round_rect(hdc, &thumb, COLOR_ACCENT, COLOR_ACCENT, widgets::px(3));
}

fn nav_pill_left(index: usize) -> i32 {
    widgets::px(NAV_START + index as i32 * NAV_BUTTON_WIDTH + NAV_PILL_INSET)
}

fn nav_button_left(index: usize) -> i32 {
    widgets::px(NAV_START + index as i32 * NAV_BUTTON_WIDTH)
}

fn blend_color(from: u32, to: u32, t: f32) -> u32 {
    let t = t.clamp(0.0, 1.0);
    let r = (((from & 0xFF) as f32) * (1.0 - t) + ((to & 0xFF) as f32) * t).round() as u32;
    let g = ((((from >> 8) & 0xFF) as f32) * (1.0 - t) + (((to >> 8) & 0xFF) as f32) * t).round() as u32;
    let b = ((((from >> 16) & 0xFF) as f32) * (1.0 - t) + (((to >> 16) & 0xFF) as f32) * t).round() as u32;
    r | (g << 8) | (b << 16)
}

fn ease_out_cubic(t: f32) -> f32 {
    let t = t.clamp(0.0, 1.0);
    1.0 - (1.0 - t).powi(3)
}

fn set_nav_page(page: Page) {
    NAV_PAINT.with(|slot| {
        if let Some(mut nav) = slot.get() {
            nav.page = page.index() as usize;
            slot.set(Some(nav));
        }
    });
}

fn draw_owner_nav(lparam: LPARAM) {
    let ptr = lparam.0 as *const DRAWITEMSTRUCT;
    if ptr.is_null() {
        return;
    }
    let item = unsafe { &*ptr };
    if item.CtlType.0 != 4 {
        return;
    }
    let id = item.CtlID as u16;
    if id != ID_NAV_BASE {
        return;
    }
    let nav = NAV_PAINT.with(|slot| slot.get());
    let Some(nav) = nav else { return };
    let motion = MOTION_PAINT.with(|slot| slot.get());
    let origin = nav_button_left(0);
    let width = widgets::px(NAV_BUTTON_WIDTH);
    let hover_index = if (ID_NAV_BASE..ID_NAV_BASE + NAV_LABELS.len() as u16)
        .contains(&(motion.hover_id))
        && (motion.hover_id - ID_NAV_BASE) as usize != nav.page
    {
        Some((motion.hover_id - ID_NAV_BASE) as usize)
    } else if (ID_NAV_BASE..ID_NAV_BASE + NAV_LABELS.len() as u16)
        .contains(&(motion.hover_old_id))
        && (motion.hover_old_id - ID_NAV_BASE) as usize != nav.page
    {
        Some((motion.hover_old_id - ID_NAV_BASE) as usize)
    } else {
        None
    };
    let hover = if motion.hover_id >= ID_NAV_BASE {
        motion.hover_amount
    } else if motion.hover_old_id >= ID_NAV_BASE {
        motion.hover_old_amount
    } else {
        0.0
    };
    unsafe {
        FillRect(item.hDC, &item.rcItem, HBRUSH(nav.header as *mut c_void));
        let pill_left = motion.nav_left - origin + item.rcItem.left;
        let pill = windows::Win32::Foundation::RECT {
            left: pill_left,
            top: item.rcItem.top + widgets::px(3),
            right: pill_left + motion.nav_width,
            bottom: item.rcItem.bottom - widgets::px(3),
        };
        fill_round_rect(item.hDC, &pill, COLOR_NAV_ACTIVE, COLOR_NAV_ACTIVE, widgets::px(15));

        SetBkMode(item.hDC, TRANSPARENT);
        SelectObject(item.hDC, HGDIOBJ(nav.bold as *mut c_void));
        for index in 0..NAV_LABELS.len() {
            let label_left = item.rcItem.left + index as i32 * width;
            let label_rect = windows::Win32::Foundation::RECT {
                left: label_left,
                top: item.rcItem.top,
                right: label_left + width,
                bottom: item.rcItem.bottom,
            };
            let overlap =
                (pill.right.min(label_rect.right) - pill.left.max(label_rect.left)).max(0) as f32;
            let active_amount = (overlap / motion.nav_width.max(1) as f32).clamp(0.0, 1.0);
            let this_hover = if hover_index == Some(index) { hover } else { 0.0 };
            let text_color = if active_amount > 0.01 {
                blend_color(nav.light, COLOR_ACCENT_DARK, active_amount)
            } else {
                blend_color(nav.muted, nav.light, this_hover * 0.7)
            };
            SetTextColor(item.hDC, COLORREF(text_color));
            draw_text_center(
                item.hDC,
                &label_rect,
                NAV_LABELS[index],
                HFONT(nav.bold as *mut c_void),
            );
        }
    }
}

fn draw_owner_button(lparam: LPARAM) {
    let ptr = lparam.0 as *const DRAWITEMSTRUCT;
    if ptr.is_null() {
        return;
    }
    let item = unsafe { &*ptr };
    if item.CtlType.0 != 4 {
        return;
    }
    let id = item.CtlID as u16;
    if (ID_NAV_BASE..ID_NAV_BASE + NAV_LABELS.len() as u16).contains(&id) {
        return;
    }
    let primary = matches!(
        id,
        ID_LAUNCH_BUTTON | ID_UPDATE_INSTALL | ID_DIAG_EXPORT
    );
    let filter_active = PROJECT_FILTER_IDS
        .iter()
        .position(|candidate| *candidate == id)
        .map(|index| FILTER_PAINT.with(|slot| slot.get()) == index)
        .unwrap_or(false);
    let disabled = item.itemState.0 & 0x0004 != 0;
    let selected = item.itemState.0 & 0x0001 != 0;
    let focus = item.itemState.0 & 0x0010 != 0;
    let motion = MOTION_PAINT.with(|slot| slot.get());
    let hover = if disabled {
        0.0
    } else if motion.hover_id == id {
        motion.hover_amount
    } else if motion.hover_old_id == id {
        motion.hover_old_amount
    } else {
        0.0
    };
    let (fill, border, text) = if disabled {
        (COLOR_ROW_ALT, COLOR_BORDER, COLOR_MUTED)
    } else if filter_active {
        (
            COLOR_ACCENT_SOFT,
            COLOR_ACCENT,
            COLOR_ACCENT_DARK,
        )
    } else if id == ID_LAUNCH_PROJECT {
        (
            blend_color(COLOR_FIELD, COLOR_BUTTON_HOVER, hover * 0.35),
            if focus { COLOR_ACCENT } else { COLOR_BORDER },
            COLOR_TEXT,
        )
    } else if primary {
        let fill = if selected {
            COLOR_PRIMARY_PRESS
        } else {
            blend_color(COLOR_PRIMARY_SOFT, COLOR_PRIMARY_HOVER, hover * 0.8)
        };
        (
            fill,
            if focus { COLOR_ACCENT } else { COLOR_PRIMARY_BORDER },
            COLOR_ACCENT_DARK,
        )
    } else {
        let fill = if selected {
            COLOR_ACCENT_SOFT
        } else {
            blend_color(COLOR_CARD, COLOR_BUTTON_HOVER, hover * 0.8)
        };
        let border = if focus {
            COLOR_ACCENT
        } else {
            blend_color(COLOR_BORDER, COLOR_ACCENT_LIGHT, hover * 0.45)
        };
        (fill, border, if selected { COLOR_ACCENT_DARK } else { COLOR_TEXT })
    };
    unsafe {
        let is_filter = PROJECT_FILTER_IDS.contains(&id);
        let radius = widgets::px(if is_filter { 10 } else { 13 });
        if hover > 0.02 || primary {
            let shadow = windows::Win32::Foundation::RECT {
                left: item.rcItem.left + widgets::px(2),
                top: item.rcItem.top + widgets::px(3),
                right: item.rcItem.right - widgets::px(2),
                bottom: item.rcItem.bottom + widgets::px(3),
            };
            fill_round_rect(item.hDC, &shadow, COLOR_SHADOW_DEEP, COLOR_SHADOW_DEEP, radius);
        }
        let body = windows::Win32::Foundation::RECT {
            left: item.rcItem.left,
            top: item.rcItem.top + if selected { widgets::px(1) } else { 0 },
            right: item.rcItem.right,
            bottom: item.rcItem.bottom,
        };
        fill_round_rect(item.hDC, &body, fill, border, radius);
        SetBkMode(item.hDC, TRANSPARENT);
        SetTextColor(item.hDC, COLORREF(text));
        let font_raw = SendMessageW(item.hwndItem, 0x0031, WPARAM(0), LPARAM(0));
        let font = HFONT(font_raw.0 as *mut c_void);
        if !font.0.is_null() {
            SelectObject(item.hDC, HGDIOBJ(font.0));
        }
        let label = widgets::get_text(item.hwndItem);
        let text_rect = windows::Win32::Foundation::RECT {
            left: body.left,
            top: body.top + (if selected { widgets::px(1) } else { 0 }) - (hover * 1.5) as i32,
            right: body.right,
            bottom: body.bottom + (if selected { widgets::px(1) } else { 0 }) - (hover * 1.5) as i32,
        };
        if id == ID_LAUNCH_PROJECT {
            let mut left_rect = text_rect;
            left_rect.left += widgets::px(16);
            left_rect.right -= widgets::px(32);
            let size = text_size(item.hDC, &label);
            unsafe {
                draw_text(
                    item.hDC,
                    left_rect.left,
                    left_rect.top + (left_rect.bottom - left_rect.top - size.cy) / 2,
                    &label,
                );
            }
        } else {
            draw_text_center(item.hDC, &text_rect, &label, font);
        }
    }
}

fn draw_launch_project_menu_item(item: &DRAWITEMSTRUCT) {
    let length = unsafe {
        SendMessageW(
            item.hwndItem,
            0x018A,
            WPARAM(item.itemID as usize),
            LPARAM(0),
        )
        .0 as usize
    };
    if length == 0 {
        return;
    }
    let mut buffer = vec![0u16; length + 1];
    unsafe {
        SendMessageW(
            item.hwndItem,
            0x0189,
            WPARAM(item.itemID as usize),
            LPARAM(buffer.as_mut_ptr() as isize),
        );
    }
    let text = String::from_utf16_lossy(&buffer[..length]);
    let selected = item.itemState.0 & 0x0001 != 0;
    unsafe {
        fill_rect_color(item.hDC, &item.rcItem, if selected { COLOR_ACCENT_SOFT } else { COLOR_FIELD });
        SetBkMode(item.hDC, TRANSPARENT);
        SetTextColor(item.hDC, COLORREF(if selected { COLOR_ACCENT_DARK } else { COLOR_TEXT }));
        let font_raw = SendMessageW(item.hwndItem, 0x0031, WPARAM(0), LPARAM(0));
        let font = HFONT(font_raw.0 as *mut c_void);
        if !font.0.is_null() {
            SelectObject(item.hDC, HGDIOBJ(font.0));
        }
        let size = text_size(item.hDC, &text);
        let text_x = item.rcItem.left + widgets::px(14);
        let text_y = item.rcItem.top + (item.rcItem.bottom - item.rcItem.top - size.cy) / 2;
        draw_text(item.hDC, text_x, text_y, &text);
        if selected {
            let marker = windows::Win32::Foundation::RECT {
                left: item.rcItem.left + widgets::px(6),
                top: item.rcItem.top + widgets::px(7),
                right: item.rcItem.left + widgets::px(9),
                bottom: item.rcItem.bottom - widgets::px(7),
            };
            fill_rect_color(item.hDC, &marker, COLOR_ACCENT);
        }
    }
}

fn draw_owner_list(lparam: LPARAM) {
    let ptr = lparam.0 as *const DRAWITEMSTRUCT;
    if ptr.is_null() {
        return;
    }
    let item = unsafe { &*ptr };
    if item.CtlType.0 != 2 {
        return;
    }
    if item.CtlID == ID_LAUNCH_PROJECT_LIST as u32 {
        draw_launch_project_menu_item(item);
        return;
    }
    if item.CtlID != ID_PROJECT_LIST as u32 {
        return;
    }
    let length = unsafe {
        SendMessageW(
            item.hwndItem,
            0x018A,
            WPARAM(item.itemID as usize),
            LPARAM(0),
        )
        .0 as usize
    };
    if length == 0 {
        return;
    }
    let mut buffer = vec![0u16; length + 1];
    unsafe {
        SendMessageW(
            item.hwndItem,
            0x0189,
            WPARAM(item.itemID as usize),
            LPARAM(buffer.as_mut_ptr() as isize),
        );
    }
    let row = String::from_utf16_lossy(&buffer[..length]);
    let fields: Vec<&str> = row.split('\t').collect();
    if fields.len() < 5 {
        return;
    }
    let selected = item.itemState.0 & 0x0001 != 0;
    let motion = MOTION_PAINT.with(|slot| slot.get());
    let hover = if motion.row_hover == item.itemID as i32 {
        motion.row_hover_amount
    } else {
        0.0
    };
    unsafe {
        SetBkMode(item.hDC, TRANSPARENT);
        fill_rect_color(item.hDC, &item.rcItem, COLOR_FIELD);
        let row_rect = windows::Win32::Foundation::RECT {
            left: item.rcItem.left + widgets::px(6),
            top: item.rcItem.top + widgets::px(2),
            right: item.rcItem.right - widgets::px(6),
            bottom: item.rcItem.bottom - widgets::px(2),
        };
        let base = if item.itemID % 2 == 0 { COLOR_ROW_ALT } else { COLOR_FIELD };
        let row_fill = if selected {
            COLOR_ACCENT_SOFT
        } else {
            blend_color(base, COLOR_ROW_HOVER, hover * 0.8)
        };
        let row_border = if selected { COLOR_ACCENT_LIGHT } else { row_fill };
        fill_round_rect(item.hDC, &row_rect, row_fill, row_border, widgets::px(10));
        if selected {
            let marker = windows::Win32::Foundation::RECT {
                left: item.rcItem.left + widgets::px(3),
                top: item.rcItem.top + widgets::px(9),
                right: item.rcItem.left + widgets::px(6),
                bottom: item.rcItem.bottom - widgets::px(9),
            };
            fill_round_rect(item.hDC, &marker, COLOR_ACCENT, COLOR_ACCENT, widgets::px(2));
        }
        let font_raw = SendMessageW(item.hwndItem, 0x0031, WPARAM(0), LPARAM(0));
        let font = HFONT(font_raw.0 as *mut c_void);
        if !font.0.is_null() {
            SelectObject(item.hDC, HGDIOBJ(font.0));
        }
        let top = item.rcItem.top;
        let bottom = item.rcItem.bottom;
        let left = item.rcItem.left;
        let score = windows::Win32::Foundation::RECT {
            left: left + widgets::px(10),
            top: top + widgets::px(5),
            right: left + widgets::px(56),
            bottom: bottom - widgets::px(5),
        };
        SetTextColor(item.hDC, COLORREF(COLOR_ACCENT_DARK));
        draw_text_center(item.hDC, &score, fields[0], font);

        let name = windows::Win32::Foundation::RECT {
            left: left + widgets::px(62),
            top,
            right: left + widgets::px(272),
            bottom,
        };
        SetTextColor(item.hDC, COLORREF(COLOR_TEXT));
        draw_text_left_center(item.hDC, &name, fields[1], font);

        let status = windows::Win32::Foundation::RECT {
            left: left + widgets::px(278),
            top,
            right: left + widgets::px(366),
            bottom,
        };
        SetTextColor(item.hDC, COLORREF(COLOR_MUTED));
        draw_text_left_center(item.hDC, &status, fields[2], font);

        let playable = windows::Win32::Foundation::RECT {
            left: left + widgets::px(370),
            top,
            right: left + widgets::px(450),
            bottom,
        };
        SetTextColor(
            item.hDC,
            COLORREF(if fields[3] == "可玩" { COLOR_ACCENT_DARK } else { COLOR_MUTED }),
        );
        draw_text_left_center(item.hDC, &playable, fields[3], font);

        let metrics = windows::Win32::Foundation::RECT {
            left: left + widgets::px(450),
            top,
            right: item.rcItem.right - widgets::px(8),
            bottom,
        };
        SetTextColor(item.hDC, COLORREF(COLOR_MUTED));
        draw_text_left_center(item.hDC, &metrics, fields[4], font);

    }
}

unsafe extern "system" fn wheel_subclass(
    hwnd: HWND,
    message: u32,
    wparam: WPARAM,
    lparam: LPARAM,
    _id: usize,
    _data: usize,
) -> LRESULT {
    if message == WM_MOUSEWHEEL_MSG {
        if let Ok(parent) = GetParent(hwnd) {
            let _ = PostMessageW(parent, WM_MOUSEWHEEL_MSG, wparam, lparam);
            return LRESULT(0);
        }
    }
    DefSubclassProc(hwnd, message, wparam, lparam)
}

fn install_wheel_subclass(hwnd: HWND) {
    unsafe {
        let _ = SetWindowSubclass(hwnd, Some(wheel_subclass), 1, 0);
    }
}

fn static_background_brush(parent: HWND, child: HWND) -> HBRUSH {
    let mut class_buffer = [0u16; 64];
    let class_len = unsafe { GetClassNameW(child, &mut class_buffer) };
    let class = String::from_utf16_lossy(&class_buffer[..class_len.max(0) as usize]);
    let theme = THEME_PAINT.with(|slot| slot.get());
    let Some(theme) = theme else {
        return HBRUSH(std::ptr::null_mut());
    };
    if class.eq_ignore_ascii_case("Edit") {
        return HBRUSH(theme.field as *mut c_void);
    }

    let mut child_rect = windows::Win32::Foundation::RECT::default();
    let mut parent_rect = windows::Win32::Foundation::RECT::default();
    let mut client_rect = windows::Win32::Foundation::RECT::default();
    unsafe {
        let _ = GetWindowRect(child, &mut child_rect);
        let _ = GetWindowRect(parent, &mut parent_rect);
        let _ = GetClientRect(parent, &mut client_rect);
    }
    let border_x = (parent_rect.right - parent_rect.left - client_rect.right) / 2;
    let border_y = parent_rect.bottom - parent_rect.top - client_rect.bottom - border_x;
    let x = child_rect.left - parent_rect.left - border_x;
    let y = child_rect.top - parent_rect.top - border_y;
    let inside = CARD_RECTS.with(|slot| {
        slot.borrow().iter().any(|(cx, cy, cw, ch)| {
            x >= widgets::px(*cx)
                && y >= widgets::px(*cy)
                && x < widgets::px(*cx + *cw)
                && y < widgets::px(*cy + *ch)
        })
    });
    let handle = if inside { theme.card } else { theme.bg };
    HBRUSH(handle as *mut c_void)
}

fn toggle_maximize(hwnd: HWND) {
    let maximized = with_app(|app| app.window_max).unwrap_or(false);
    let mut current = RECT::default();
    unsafe { let _ = GetWindowRect(hwnd, &mut current); }
    if maximized {
        let restore = with_app(|app| app.restore_rect).unwrap_or(current);
        unsafe {
            let _ = SetWindowPos(hwnd, HWND::default(), restore.left, restore.top,
                restore.right - restore.left, restore.bottom - restore.top, 0x0004);
        }
        with_app(|app| app.window_max = false);
    } else {
        let mut work = RECT::default();
        unsafe {
            let _ = SystemParametersInfoW(0x0030, 0, &mut work as *mut RECT as *mut c_void, 0);
            let _ = SetWindowPos(hwnd, HWND::default(), work.left, work.top,
                work.right - work.left, work.bottom - work.top, 0x0004);
        }
        with_app(|app| {
            app.restore_rect = current;
            app.window_max = true;
        });
    }
}

fn class_name_is(class: &[u16], name: &str) -> bool {
    let bytes = name.as_bytes();
    class.len() == bytes.len()
        && class
            .iter()
            .zip(bytes)
            .all(|(unit, byte)| *unit == *byte as u16)
}

fn caption_hit(hwnd: HWND, x: i32, y: i32) -> u8 {
    if y < widgets::px(4) || y > widgets::px(40) {
        return 0;
    }
    let mut client = RECT::default();
    unsafe {
        let _ = GetClientRect(hwnd, &mut client);
    }
    if x >= client.right - widgets::px(46) {
        3
    } else if x >= client.right - widgets::px(92) {
        2
    } else if x >= client.right - widgets::px(138) {
        1
    } else {
        0
    }
}

unsafe extern "system" fn wnd_proc(
    hwnd: HWND,
    message: u32,
    wparam: WPARAM,
    lparam: LPARAM,
) -> LRESULT {
    if message == WM_APP_CLOSE {
        unsafe {
            let _ = DestroyWindow(hwnd);
        }
        return LRESULT(0);
    }
    if message == WM_CREATE_MSG {
        let app = App::new(hwnd);
        APP.with(|slot| {
            *slot.borrow_mut() = Some(app);
        });
        with_app(|app| {
            app.create_nav();
            app.navigate(Page::Launch);
            app.start_motion_timer();
            app.start_catalog_refresh();
        });
        unsafe {
            let _ = PostMessageW(hwnd, WM_APP_REPAINT, WPARAM(0), LPARAM(0));
        }
        return LRESULT(0);
    }
    if message == WM_DRAWITEM_MSG {
        draw_owner_nav(lparam);
        draw_owner_button(lparam);
        draw_owner_list(lparam);
        return LRESULT(0);
    }
    if message == WM_ERASEBKGND_MSG {
        return LRESULT(1);
    }
    if message == WM_CTLCOLORSTATIC_MSG {
        let hdc = windows::Win32::Graphics::Gdi::HDC(wparam.0 as *mut c_void);
        let theme = THEME_PAINT.with(|slot| slot.get());
        if let Some(theme) = theme {
            unsafe {
                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, COLORREF(theme.text));
            }
            let brush = static_background_brush(hwnd, HWND(lparam.0 as *mut c_void));
            if !brush.0.is_null() {
                return LRESULT(brush.0 as isize);
            }
            return LRESULT(theme.bg);
        }
        return LRESULT(0);
    }
    if message == WM_CTLCOLORBTN_MSG {
        let hdc = windows::Win32::Graphics::Gdi::HDC(wparam.0 as *mut c_void);
        let child = HWND(lparam.0 as *mut c_void);
        if child == widgets::child(hwnd, ID_NAV_BASE) {
            if let Some(nav) = NAV_PAINT.with(|slot| slot.get()) {
                unsafe {
                    SetBkMode(hdc, TRANSPARENT);
                    SetBkColor(hdc, COLORREF(COLOR_HEADER));
                }
                return LRESULT(nav.header);
            }
        }
        let theme = THEME_PAINT.with(|slot| slot.get());
        if let Some(theme) = theme {
            unsafe {
                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, COLORREF(theme.text));
                SetBkColor(hdc, COLORREF(COLOR_BG));
            }
            let brush = static_background_brush(hwnd, child);
            if !brush.0.is_null() {
                return LRESULT(brush.0 as isize);
            }
            return LRESULT(theme.bg);
        }
        return LRESULT(0);
    }
    if message == WM_CTLCOLOREDIT_MSG || message == WM_CTLCOLORLISTBOX_MSG {
        let hdc = windows::Win32::Graphics::Gdi::HDC(wparam.0 as *mut c_void);
        let theme = THEME_PAINT.with(|slot| slot.get());
        if let Some(theme) = theme {
            unsafe {
                SetBkMode(hdc, OPAQUE);
                SetBkColor(hdc, COLORREF(COLOR_FIELD));
                SetTextColor(hdc, COLORREF(theme.text));
            }
            return LRESULT(theme.field);
        }
        return LRESULT(0);
    }
    if message == 0x00A1 && (wparam.0 & 0xFFFF) == 20 {
        unsafe {
            let _ = PostMessageW(hwnd, WM_APP_CLOSE, WPARAM(0), LPARAM(0));
        }
        return LRESULT(0);
    }
    if message == 0x0200 {
        let x = (lparam.0 as u32 & 0xffff) as i16 as i32;
        let y = ((lparam.0 as u32 >> 16) & 0xffff) as i16 as i32;
        let hit = caption_hit(hwnd, x, y);
        let changed = with_app(|app| {
            if app.caption_hover != hit {
                app.caption_hover = hit;
                true
            } else {
                false
            }
        })
        .unwrap_or(false);
        if changed {
            unsafe {
                let _ = InvalidateRect(hwnd, None, false);
            }
        }
    }
    if message == 0x0203 {
        let x = (lparam.0 as u32 & 0xffff) as i16 as i32;
        let y = ((lparam.0 as u32 >> 16) & 0xffff) as i16 as i32;
        if caption_hit(hwnd, x, y) == 0 && y <= widgets::px(64) {
            toggle_maximize(hwnd);
            return LRESULT(0);
        }
    }
    if message == 0x0201 {
        let x = (lparam.0 as u32 & 0xffff) as i16 as i32;
        let y = ((lparam.0 as u32 >> 16) & 0xffff) as i16 as i32;
        let hit = caption_hit(hwnd, x, y);
        match hit {
            1 => {
                unsafe { let _ = ShowWindow(hwnd, SW_MINIMIZE); }
                return LRESULT(0);
            }
            2 => {
                toggle_maximize(hwnd);
                return LRESULT(0);
            }
            3 => {
                unsafe {
                    let _ = PostMessageW(hwnd, WM_APP_CLOSE, WPARAM(0), LPARAM(0));
                }
                return LRESULT(0);
            }
            _ => {}
        }
        if y <= widgets::px(64) {
            unsafe {
                ReleaseCapture();
                let _ = SendMessageW(hwnd, 0x00A1, WPARAM(2), LPARAM(0));
            }
            return LRESULT(0);
        }
    }
    if message == WM_MOUSEWHEEL_MSG {
        let x = (lparam.0 as u32 & 0xffff) as i16 as i32;
        let y = ((lparam.0 as u32 >> 16) & 0xffff) as i16 as i32;
        let child = unsafe { WindowFromPoint(POINT { x, y }) };
        if !child.0.is_null() {
            let id = unsafe { GetDlgCtrlID(child) } as u16;
            let delta = ((wparam.0 as u32 >> 16) & 0xffff) as i16;
            let lines = if delta < 0 { 3 } else { -3 };
            if id == ID_PROJECT_LIST || id == ID_LAUNCH_PROJECT_LIST {
                unsafe {
                    let count = SendMessageW(child, LB_GETCOUNT_MSG, WPARAM(0), LPARAM(0)).0 as i32;
                    let top = SendMessageW(child, LB_GETTOPINDEX_MSG, WPARAM(0), LPARAM(0)).0 as i32;
                    let visible = if id == ID_LAUNCH_PROJECT_LIST {
                        let mut client = RECT::default();
                        let _ = GetClientRect(child, &mut client);
                        let item_height =
                            SendMessageW(child, 0x01A1, WPARAM(0), LPARAM(0)).0 as i32;
                        (client.bottom / item_height.max(1)).max(1)
                    } else {
                        10
                    };
                    let max_top = (count - visible).max(0);
                    let next = (top + lines).clamp(0, max_top);
                    let _ = SendMessageW(child, LB_SETTOPINDEX_MSG, WPARAM(next as usize), LPARAM(0));
                    let _ = InvalidateRect(hwnd, None, false);
                }
                return LRESULT(0);
            }
            if matches!(id, ID_PROJECT_DETAIL | ID_UPDATE_NOTES | ID_DIAG_REPORT | ID_LOGS_TEXT) {
                unsafe {
                    let _ = SendMessageW(child, EM_LINESCROLL_MSG, WPARAM(0), LPARAM(lines as isize));
                    let _ = InvalidateRect(hwnd, None, false);
                }
                return LRESULT(0);
            }
        }
    }
    if message == WM_APP_REPAINT {
        unsafe {
            let _ = windows::Win32::Graphics::Gdi::RedrawWindow(
                hwnd,
                None,
                None,
                REDRAW_WINDOW_FLAGS(0x0001 | 0x0020 | 0x0080),
            );
            let _ = UpdateWindow(hwnd);
        }
        return LRESULT(0);
    }
    if message == WM_DESTROY_MSG {
        unsafe {
            let _ = KillTimer(hwnd, TIMER_MOTION);
        }
        let app = APP.with(|slot| slot.borrow_mut().take());
        if let Some(app) = app {
            let fonts = [app.fonts.ui, app.fonts.bold, app.fonts.title, app.fonts.mono];
            for font in fonts {
                if !font.0.is_null() {
                    unsafe {
                        let _ = DeleteObject(HGDIOBJ(font.0));
                    }
                }
            }
            let brushes = [
                app.bg_brush,
                app.card_brush,
                app.header_brush,
                app.accent_brush,
                app.field_brush,
                app.border_brush,
                app.shadow_brush,
                app.accent_soft_brush,
                app.row_alt_brush,
                app.warn_brush,
            ];
            for brush in brushes {
                if !brush.0.is_null() {
                    unsafe {
                        let _ = DeleteObject(HGDIOBJ(brush.0));
                    }
                }
            }
        }
        unsafe {
            PostQuitMessage(0);
        }
        return LRESULT(0);
    }

    let result = APP.with(|slot| match slot.try_borrow_mut() {
        Ok(mut slot) => slot
            .as_mut()
            .map(|app| app.handle(hwnd, message, wparam, lparam)),
        Err(_) => None,
    });
    match result {
        Some(result) => result,
        None => unsafe { DefWindowProcW(hwnd, message, wparam, lparam) },
    }
}

fn with_app<R>(f: impl FnOnce(&mut App) -> R) -> Option<R> {
    APP.with(|slot| {
        let mut slot = slot.borrow_mut();
        slot.as_mut().map(f)
    })
}
