use malvado::{Storage, StorageOptions};

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let options = StorageOptions::new("org.malvado.high-scores");
    let options = match std::env::var_os("MALVADO_STORAGE_DIR") {
        Some(path) => options.directory(path),
        None => options,
    };
    let storage = Storage::new(options)?;
    match storage.read("highscores.txt")? {
        None => println!("No score file yet."),
        Some(bytes) if bytes == b"Ada 1200\n" => {
            print!("Previous score: {}", String::from_utf8(bytes)?);
        }
        Some(_) => {
            println!("Invalid score text; leaving it unchanged.");
            return Ok(());
        }
    }
    storage.write("highscores.txt", b"Ada 1200\n")?;
    println!("Saved Ada 1200.");
    Ok(())
}
