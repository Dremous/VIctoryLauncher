fn main() {
    #[cfg(windows)]
    {
        let mut res = winres::WindowsResource::new();
        res.set_icon("assets/launcher.ico");
        res.set_manifest_file("assets/app.manifest");
        res.set("FileDescription", "VI Port Launcher");
        res.set("ProductName", "VI Port Launcher");
        res.set("FileVersion", "0.8.10.0");
        res.set("ProductVersion", "0.8.10.0");
        if let Err(error) = res.compile() {
            println!("cargo:warning=winres: {error}");
        }
    }
}
