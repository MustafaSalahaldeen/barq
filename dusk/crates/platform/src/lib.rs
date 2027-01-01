//! Everything Dusk asks of Windows. `unsafe` lives here (and where pictures are drawn, in `dusk-ui`), behind
//! functions that are safe to call: handles are closed by guards, buffers are as long as Windows is told.
//! What blocks for long is meant for a thread of its own; each module says so.
#![cfg(windows)]
#![allow(non_upper_case_globals)] // constants are named as Windows names them

pub mod apps;
pub mod bench;
pub mod brightness;
pub mod disks;
pub mod files;
pub mod gamma;
pub mod hardware;
pub mod input;
pub mod install;
pub mod media;
pub mod net;
pub mod paste;
pub mod processes;
pub mod screens;
pub mod services;
pub mod session;
pub mod stats;
pub mod taskbar;
pub mod uses;
pub mod util;
pub mod wins;
