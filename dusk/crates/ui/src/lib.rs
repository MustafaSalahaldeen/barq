//! How Dusk looks and how it is touched: a small immediate-mode toolkit on Direct2D and DirectWrite.
//! A view draws itself from the state it has and learns in the same call what was clicked; nothing is drawn while
//! nothing changes.
#![cfg(windows)]

pub mod gfx;
mod icons_data;
pub mod theme;
pub mod ui;
pub mod widgets;
pub mod window;

pub use dusk_core::geom::{PxRect, Rect, rect};
pub use gfx::{Align, C, Gfx, Style};
pub use theme::{Glass, Theme};
pub use ui::{Input, Key, Mem, Resp, Ui, id};
pub use widgets::*;
