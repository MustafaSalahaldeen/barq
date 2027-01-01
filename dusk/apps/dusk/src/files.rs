use crate::shell::{Cx, View};
use dusk_ui::*;
pub struct Files(crate::chrome::Chrome);
impl Files { pub fn new(_: &str, _: &mut Cx) -> Files { Files(Default::default()) } }
impl View for Files { fn draw(&mut self, ui: &mut Ui, cx: &mut Cx) { self.0.begin(ui, cx, 237.0); self.0.title(ui, "files", "Files", false); self.0.end(ui, cx); } }
