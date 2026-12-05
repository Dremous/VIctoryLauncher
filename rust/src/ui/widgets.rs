use std::cell::Cell;
use std::ffi::c_void;

use windows::core::PCWSTR;
use windows::Win32::Foundation::{HWND, LPARAM, WPARAM};
use windows::Win32::Graphics::Gdi::{DeleteObject, HFONT, HGDIOBJ};
use windows::Win32::UI::WindowsAndMessaging::{
    CreateWindowExW, GetDlgItem, GetWindowTextLengthW, GetWindowTextW, SendMessageW,
    SetWindowTextW, HMENU, WINDOW_EX_STYLE, WINDOW_STYLE,
};

pub const WS_CHILD_VISIBLE: u32 = 0x5000_0000;
pub const WS_BORDER: u32 = 0x0080_0000;
pub const WS_VSCROLL: u32 = 0x0020_0000;
pub const WS_TABSTOP: u32 = 0x0001_0000;
pub const ES_AUTOHSCROLL: u32 = 0x0000_0080;
pub const ES_MULTILINE: u32 = 0x0000_0004;
pub const ES_READONLY: u32 = 0x0000_0800;
pub const ES_AUTOVSCROLL: u32 = 0x0000_0040;
pub const BS_PUSHBUTTON: u32 = 0x0000_0000;
pub const BS_GROUPBOX: u32 = 0x0000_0007;
pub const BS_OWNERDRAW: u32 = 0x0000_000B;
pub const SS_OWNERDRAW: u32 = 0x0000_000B;
pub const CBS_DROPDOWNLIST: u32 = 0x0000_0003;
pub const LBS_NOTIFY: u32 = 0x0000_0001;
pub const LBS_OWNERDRAWFIXED: u32 = 0x0000_0010;
pub const LBS_HASSTRINGS: u32 = 0x0000_0040;

thread_local! {
    static UI_SCALE: Cell<f32> = Cell::new(1.0);
}

pub fn set_scale(scale: f32) {
    UI_SCALE.with(|slot| slot.set(scale.clamp(0.8, 4.0)));
}

pub fn scale() -> f32 {
    UI_SCALE.with(|slot| slot.get())
}

pub fn px(value: i32) -> i32 {
    (value as f32 * scale()).round() as i32
}

pub fn to_wide(text: &str) -> Vec<u16> {
    let mut wide: Vec<u16> = text.encode_utf16().collect();
    wide.push(0);
    wide
}

pub fn class(name: &str) -> Vec<u16> {
    to_wide(name)
}

pub fn set_text(hwnd: HWND, text: &str) {
    let normalized = text.replace("\r\n", "\n");
    let normalized = normalized.replace('\r', "");
    let normalized = normalized.replace('\n', "\r\n");
    let wide = to_wide(&normalized);
    unsafe {
        let _ = SetWindowTextW(hwnd, PCWSTR(wide.as_ptr()));
    }
}

pub fn set_cue_banner(hwnd: HWND, text: &str) {
    if hwnd.0.is_null() {
        return;
    }
    let wide = to_wide(text);
    unsafe {
        SendMessageW(
            hwnd,
            0x1501,
            WPARAM(0),
            LPARAM(wide.as_ptr() as isize),
        );
    }
}

pub fn get_text(hwnd: HWND) -> String {
    unsafe {
        let length = GetWindowTextLengthW(hwnd);
        if length <= 0 {
            return String::new();
        }
        let mut buffer = vec![0u16; length as usize + 1];
        let copied = GetWindowTextW(hwnd, &mut buffer);
        String::from_utf16_lossy(&buffer[..copied.max(0) as usize])
    }
}

pub fn set_font(hwnd: HWND, font: HFONT) {
    unsafe {
        SendMessageW(
            hwnd,
            0x0030,
            WPARAM(font.0 as usize),
            LPARAM(1),
        );
    }
}

pub fn control(
    parent: HWND,
    instance: windows::Win32::Foundation::HINSTANCE,
    class_name: &str,
    text: &str,
    style: u32,
    x: i32,
    y: i32,
    width: i32,
    height: i32,
    id: u16,
    font: HFONT,
) -> HWND {
    let class_wide = to_wide(class_name);
    let text_wide = to_wide(text);
    let menu = if id == 0 {
        HMENU(std::ptr::null_mut())
    } else {
        HMENU(id as usize as *mut c_void)
    };
    let hwnd = unsafe {
        CreateWindowExW(
            WINDOW_EX_STYLE(0),
            PCWSTR(class_wide.as_ptr()),
            PCWSTR(text_wide.as_ptr()),
            WINDOW_STYLE(style),
            px(x),
            px(y),
            px(width),
            px(height),
            parent,
            menu,
            instance,
            None,
        )
    }
    .unwrap_or(HWND(std::ptr::null_mut()));
    if !hwnd.0.is_null() {
        set_font(hwnd, font);
    }
    hwnd
}

pub fn label(
    parent: HWND,
    instance: windows::Win32::Foundation::HINSTANCE,
    text: &str,
    x: i32,
    y: i32,
    width: i32,
    height: i32,
    font: HFONT,
) -> HWND {
    label_with_id(parent, instance, text, x, y, width, height, 0, font)
}

pub fn label_with_id(
    parent: HWND,
    instance: windows::Win32::Foundation::HINSTANCE,
    text: &str,
    x: i32,
    y: i32,
    width: i32,
    height: i32,
    id: u16,
    font: HFONT,
) -> HWND {
    control(
        parent,
        instance,
        "STATIC",
        text,
        WS_CHILD_VISIBLE | 0x0000_0000,
        x,
        y,
        width,
        height,
        id,
        font,
    )
}

fn edit_impl(
    parent: HWND,
    instance: windows::Win32::Foundation::HINSTANCE,
    text: &str,
    x: i32,
    y: i32,
    width: i32,
    height: i32,
    id: u16,
    font: HFONT,
    multiline: bool,
    readonly: bool,
    border: bool,
) -> HWND {
    let mut style = WS_CHILD_VISIBLE | WS_TABSTOP;
    if border {
        style |= WS_BORDER;
    }
    if multiline {
        style |= ES_MULTILINE | ES_AUTOVSCROLL;
    } else {
        style |= ES_AUTOHSCROLL;
    }
    if readonly {
        style |= ES_READONLY;
    }
    control(
        parent,
        instance,
        "EDIT",
        text,
        style,
        x,
        y,
        width,
        height,
        id,
        font,
    )
}

pub fn edit(
    parent: HWND,
    instance: windows::Win32::Foundation::HINSTANCE,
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
    edit_impl(parent, instance, text, x, y, width, height, id, font, multiline, readonly, true)
}

pub fn edit_flat(
    parent: HWND,
    instance: windows::Win32::Foundation::HINSTANCE,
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
    edit_impl(parent, instance, text, x, y, width, height, id, font, multiline, readonly, false)
}

pub fn field_frame(
    parent: HWND,
    instance: windows::Win32::Foundation::HINSTANCE,
    x: i32,
    y: i32,
    width: i32,
    height: i32,
    font: HFONT,
) -> HWND {
    control(
        parent,
        instance,
        "STATIC",
        "",
        WS_CHILD_VISIBLE | SS_OWNERDRAW,
        x,
        y,
        width,
        height,
        0,
        font,
    )
}

pub fn button(
    parent: HWND,
    instance: windows::Win32::Foundation::HINSTANCE,
    text: &str,
    x: i32,
    y: i32,
    width: i32,
    height: i32,
    id: u16,
    font: HFONT,
) -> HWND {
    control(
        parent,
        instance,
        "BUTTON",
        text,
        WS_CHILD_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
        x,
        y,
        width,
        height,
        id,
        font,
    )
}

pub fn group(
    parent: HWND,
    instance: windows::Win32::Foundation::HINSTANCE,
    text: &str,
    x: i32,
    y: i32,
    width: i32,
    height: i32,
    id: u16,
    font: HFONT,
) -> HWND {
    // Avoid BS_GROUPBOX: Wine's group box theme paints an opaque black
    // rectangle. A bold caption over the page background reads cleanly and
    // remains fully portable across themes.
    let _ = height;
    control(
        parent,
        instance,
        "STATIC",
        text,
        WS_CHILD_VISIBLE,
        x + 10,
        y + 3,
        width - 20,
        26,
        id,
        font,
    )
}

pub fn combo(
    parent: HWND,
    instance: windows::Win32::Foundation::HINSTANCE,
    x: i32,
    y: i32,
    width: i32,
    height: i32,
    id: u16,
    font: HFONT,
) -> HWND {
    control(
        parent,
        instance,
        "COMBOBOX",
        "",
        WS_CHILD_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
        x,
        y,
        width,
        height,
        id,
        font,
    )
}

pub fn listbox(
    parent: HWND,
    instance: windows::Win32::Foundation::HINSTANCE,
    x: i32,
    y: i32,
    width: i32,
    height: i32,
    id: u16,
    font: HFONT,
) -> HWND {
    control(
        parent,
        instance,
        "LISTBOX",
        "",
        WS_CHILD_VISIBLE | WS_BORDER | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY,
        x,
        y,
        width,
        height,
        id,
        font,
    )
}

pub fn listbox_flat(
    parent: HWND,
    instance: windows::Win32::Foundation::HINSTANCE,
    x: i32,
    y: i32,
    width: i32,
    height: i32,
    id: u16,
    font: HFONT,
) -> HWND {
    control(
        parent,
        instance,
        "LISTBOX",
        "",
        WS_CHILD_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS,
        x,
        y,
        width,
        height,
        id,
        font,
    )
}

pub fn list_set_item_height(hwnd: HWND, height: i32) {
    unsafe {
        SendMessageW(hwnd, 0x01A0, WPARAM(0), LPARAM(height as isize));
    }
}

pub fn combo_add(hwnd: HWND, text: &str) {
    let wide = to_wide(text);
    unsafe {
        SendMessageW(hwnd, 0x0143, WPARAM(0), LPARAM(wide.as_ptr() as isize));
    }
}

pub fn combo_select(hwnd: HWND, index: i32) {
    unsafe {
        SendMessageW(hwnd, 0x014E, WPARAM(index as usize), LPARAM(0));
    }
}

pub fn combo_index(hwnd: HWND) -> i32 {
    unsafe { SendMessageW(hwnd, 0x0147, WPARAM(0), LPARAM(0)).0 as i32 }
}

pub fn list_add(hwnd: HWND, text: &str) {
    let wide = to_wide(text);
    unsafe {
        SendMessageW(hwnd, 0x0180, WPARAM(0), LPARAM(wide.as_ptr() as isize));
    }
}

pub fn list_clear(hwnd: HWND) {
    unsafe {
        SendMessageW(hwnd, 0x0184, WPARAM(0), LPARAM(0));
    }
}

pub fn list_select(hwnd: HWND, index: i32) {
    unsafe {
        SendMessageW(hwnd, 0x0186, WPARAM(index as usize), LPARAM(0));
    }
}

pub fn list_index(hwnd: HWND) -> i32 {
    unsafe { SendMessageW(hwnd, 0x0188, WPARAM(0), LPARAM(0)).0 as i32 }
}

pub fn child(parent: HWND, id: u16) -> HWND {
    unsafe { GetDlgItem(parent, id as i32).unwrap_or(HWND(std::ptr::null_mut())) }
}

pub fn delete_font(font: HFONT) {
    if !font.0.is_null() {
        unsafe {
            let _ = DeleteObject(HGDIOBJ(font.0));
        }
    }
}
