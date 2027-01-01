//! Icon, version and manifest. Without the manifest Windows would blow the windows up on a sharp display.
fn main() {
    println!("cargo:rerun-if-changed=../../assets");
    if std::env::var("CARGO_CFG_WINDOWS").is_err() {
        return;
    }
    let mut r = winresource::WindowsResource::new();
    r.set_icon("../../assets/dusk.ico").set_manifest_file("../../assets/dusk.manifest").set("FileDescription", "Dusk recovery").set("ProductName", "Dusk");
    if let Err(e) = r.compile() {
        panic!("the resources could not be built: {e}");
    }
}
