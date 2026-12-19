use std::{env, fs, io};
use std::path::{Path, PathBuf};
use std::process::Command;

const MANIFESTS: [&str; 2] = ["package.json", "package-lock.json"];
const BUILD_FILES: [&str; 3] = ["index.html", "tsconfig.json", "vite.config.ts"];

fn main() -> io::Result<()>
{
  println!("cargo::rerun-if-changed=frontend/src");
  for file in MANIFESTS.iter().chain(&BUILD_FILES)
  {
    println!("cargo::rerun-if-changed=frontend/{file}");
  }

  let frontend = Path::new("frontend");
  let out_dir = PathBuf::from(env::var_os("OUT_DIR").unwrap());
  let workspace = out_dir.join("frontend");
  let frontend_dist = out_dir.join("frontend-dist");

  // npm ci replaces node_modules, so keep Cargo's copy separate from the editor's.
  fs::create_dir_all(&workspace)?;
  install_dependencies(frontend, &workspace)?;

  for file in BUILD_FILES
  {
    fs::copy(frontend.join(file), workspace.join(file))?;
  }

  // OUT_DIR persists across builds. Drop deleted or renamed source files.
  let src = workspace.join("src");
  if src.exists()
  {
    fs::remove_dir_all(&src)?;
  }
  copy_directory(&frontend.join("src"), &src)?;

  let status = Command::new("npm")
      .current_dir(&workspace)
      .args(["run", "build", "--", "--outDir"])
      .arg(&frontend_dist)
      .arg("--emptyOutDir")
      .env("VITE_ZIKRON_VERSION", env!("CARGO_PKG_VERSION"))
      .status()
      .expect("Failed to execute npm");

  assert!(status.success(), "Frontend build failed: {status}");
  Ok(())
}

fn install_dependencies(frontend: &Path, workspace: &Path) -> io::Result<()>
{
  let installed = workspace.join("node_modules/.zikron-installed");
  for file in MANIFESTS
  {
    let source = fs::read(frontend.join(file))?;
    let cached = workspace.join(file);
    if !cached.is_file() || fs::read(&cached)? != source
    {
      if installed.exists()
      {
        fs::remove_file(&installed)?;
      }
      fs::write(cached, source)?;
    }
  }

  // Only mark the install complete after npm succeeds, so a failed run retries.
  if !installed.is_file()
  {
    let status = Command::new("npm")
        .current_dir(workspace)
        .args(["ci", "--include=dev", "--no-audit", "--no-fund"])
        .status()
        .expect("Failed to execute npm");

    assert!(status.success(), "Frontend dependency installation failed: {status}");
    fs::write(installed, "")?;
  }
  Ok(())
}

fn copy_directory(source: &Path, destination: &Path) -> io::Result<()>
{
  fs::create_dir_all(destination)?;
  for entry in fs::read_dir(source)?
  {
    let entry = entry?;
    let target = destination.join(entry.file_name());
    if entry.file_type()?.is_dir()
    {
      copy_directory(&entry.path(), &target)?;
    }
    else
    {
      fs::copy(entry.path(), target)?;
    }
  }
  Ok(())
}
