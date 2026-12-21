use std::sync::Mutex;

use tauri::{
    image::Image,
    menu::{MenuBuilder, MenuItem, MenuItemBuilder},
    tray::{MouseButton, MouseButtonState, TrayIconBuilder, TrayIconEvent},
    AppHandle, Manager, State, WindowEvent,
};

const TRAY_ID: &str = "airami-tray";

pub struct TrayStatusItem {
    pub status_item: Mutex<Option<MenuItem<tauri::Wry>>>,
}

impl Default for TrayStatusItem {
    fn default() -> Self {
        Self {
            status_item: Mutex::new(None),
        }
    }
}

fn led_rgb(label: Option<&str>) -> [u8; 3] {
    match label {
        Some("AMAN") => [0x0a, 0xac, 0x23],
        Some("BERESIKO") => [0xfb, 0xb3, 0x15],
        Some("BAHAYA") => [0xdc, 0x3c, 0x3d],
        _ => [0x85, 0x85, 0x8d],
    }
}

/// Generates a crisp 32x32 RGBA graphite badge with a status-colored LED dot.
fn render_status_icon(label: Option<&str>) -> Image<'static> {
    let size: u32 = 32;
    let center = (size as f32 - 1.0) / 2.0;
    let bg = [0x14u8, 0x14, 0x15];
    let ring = [0x3b, 0x72, 0xe0];
    let dot = led_rgb(label);
    let mut rgba = vec![0u8; (size * size * 4) as usize];

    for y in 0..size {
        for x in 0..size {
            let dx = x as f32 - center;
            let dy = y as f32 - center;
            let dist = (dx * dx + dy * dy).sqrt();
            let idx = ((y * size + x) * 4) as usize;

            if dist <= 15.0 {
                let mut color = bg;
                let mut alpha = 255u8;
                if dist > 14.0 {
                    alpha = ((15.0 - dist).clamp(0.0, 1.0) * 255.0) as u8;
                }
                // Subtle cobalt outer ring
                if (12.0..=14.0).contains(&dist) {
                    color = ring;
                }
                // Central LED indicator dot
                if dist <= 8.0 {
                    color = dot;
                } else if dist < 9.0 {
                    let t = (9.0 - dist).clamp(0.0, 1.0);
                    for c in 0..3 {
                        color[c] = (bg[c] as f32 * (1.0 - t) + dot[c] as f32 * t) as u8;
                    }
                }
                rgba[idx] = color[0];
                rgba[idx + 1] = color[1];
                rgba[idx + 2] = color[2];
                rgba[idx + 3] = alpha;
            }
        }
    }

    Image::new_owned(rgba, size, size)
}

fn show_main_window(app: &AppHandle) {
    if let Some(window) = app.get_webview_window("main") {
        let _ = window.show();
        let _ = window.unminimize();
        let _ = window.set_focus();
    }
}

pub fn setup_tray(app: &mut tauri::App) -> tauri::Result<()> {
    let show_item = MenuItemBuilder::with_id("show", "Show Airami").build(app)?;
    let status_item = MenuItemBuilder::with_id("status", "Status: Waiting for data")
        .enabled(false)
        .build(app)?;
    let quit_item = MenuItemBuilder::with_id("quit", "Quit Airami").build(app)?;

    if let Ok(mut slot) = app.state::<TrayStatusItem>().status_item.lock() {
        *slot = Some(status_item.clone());
    }

    let menu = MenuBuilder::new(app)
        .item(&show_item)
        .item(&status_item)
        .separator()
        .item(&quit_item)
        .build()?;

    TrayIconBuilder::with_id(TRAY_ID)
        .icon(render_status_icon(None))
        .tooltip("Airami — Waiting for data")
        .menu(&menu)
        .show_menu_on_left_click(false)
        .on_menu_event(|app, event| match event.id().as_ref() {
            "show" => show_main_window(app),
            "quit" => app.exit(0),
            _ => {}
        })
        .on_tray_icon_event(|tray, event| {
            if let TrayIconEvent::Click {
                button: MouseButton::Left,
                button_state: MouseButtonState::Up,
                ..
            } = event
            {
                show_main_window(tray.app_handle());
            }
        })
        .build(app)?;

    // Minimize to tray on close so realtime monitoring & alerts keep running (option 2A).
    if let Some(window) = app.get_webview_window("main") {
        let win = window.clone();
        window.on_window_event(move |event| {
            if let WindowEvent::CloseRequested { api, .. } = event {
                api.prevent_close();
                let _ = win.hide();
            }
        });
    }

    Ok(())
}

#[tauri::command]
pub fn update_tray_status(
    app: AppHandle,
    state: State<'_, TrayStatusItem>,
    label: Option<String>,
    temp: Option<f64>,
    sg: Option<f64>,
) {
    let label_str = label.as_deref().unwrap_or("OFFLINE");
    let mut parts = vec![label_str.to_string()];
    if let Some(t) = temp {
        parts.push(format!("{t:.1} °C"));
    }
    if let Some(g) = sg {
        parts.push(format!("SG {g:.0}"));
    }
    let summary = format!("Airami — {}", parts.join(" · "));

    if let Some(tray) = app.tray_by_id(TRAY_ID) {
        let _ = tray.set_tooltip(Some(summary.as_str()));
        let _ = tray.set_icon(Some(render_status_icon(label.as_deref())));
    }
    if let Ok(slot) = state.status_item.lock() {
        if let Some(item) = slot.as_ref() {
            let _ = item.set_text(format!("Status: {}", parts.join(" · ")));
        }
    }
}
