use crate::shell::{Cx, View};
use dusk_ui::*;
pub struct Settings(crate::chrome::Chrome);
impl Settings { pub fn new(_: &str) -> Settings { Settings(Default::default()) } }
impl View for Settings { fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) { self.0.begin(ui, cx, 237.0); self.0.title(ui, "settings", "Settings", false); self.0.end(ui, cx); } }
