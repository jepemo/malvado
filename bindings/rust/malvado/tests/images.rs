// Malvado 2; SPDX-License-Identifier: Apache-2.0
use malvado::{
    Error, Game,
    drawing::Rectangle,
    graphic::{BLUE, GREEN, RED, TRANSPARENT, WHITE},
    image::{Blit, BlitMode, Image, ImageFormat, Transform},
    window::{Color, Window},
};
use std::{cell::RefCell, path::Path, rc::Rc};
unsafe extern "C" {
    fn malvado_test_pixel(x: i32, y: i32, r: i32, g: i32, b: i32) -> i32;
}
fn pixel(x: i32, y: i32, color: Color) {
    // SAFETY: active main-thread frame; the test helper copies a pixel only.
    assert_eq!(
        unsafe { malvado_test_pixel(x, y, color.r.into(), color.g.into(), color.b.into()) },
        1,
        "pixel at {x},{y}"
    );
}
fn invalid<T>(result: Result<T, Error>) {
    assert!(matches!(result, Err(Error::InvalidArgument)));
}
fn mutable_images(png: &[u8]) {
    let window = Rc::new(Window::open(160, 120, "Rust mutable images").unwrap());
    for (width, height) in [(0, 1), (1, -1), (8193, 1)] {
        invalid(Image::create(window.clone(), width, height, RED));
    }
    invalid(Image::mutable_from_png(window.clone(), b"not png"));
    let image = Image::create(window.clone(), 4, 2, TRANSPARENT).unwrap();
    assert!(image.is_mutable() && image.size() == (4, 2));
    assert_eq!(image.get_pixels(None).unwrap(), vec![0; 32]);

    // A clone shares its pixels. A deep copy has its own pixels.
    let shared = image.clone();
    let copy = image.deep_copy().unwrap();
    image.set_pixel(3, 1, RED).unwrap();
    assert_eq!(shared.get_pixel(3, 1).unwrap(), RED);
    assert_eq!(copy.get_pixel(3, 1).unwrap(), TRANSPARENT);
    invalid(image.set_pixel(4, 0, RED));
    invalid(image.get_pixel(0, -1));

    let area = |x, y, width, height| Rectangle {
        x,
        y,
        width,
        height,
    };
    image.fill(GREEN, area(0, 0, 2, 2)).unwrap();
    for bad in [area(0, 0, 0, 0), area(3, 0, 2, 1), area(-1, 0, 1, 1)] {
        invalid(image.fill(GREEN, bad));
        invalid(image.crop(bad));
        invalid(image.get_pixels(Some(bad)));
        invalid(image.set_pixels(&[], Some(bad)));
        invalid(image.blit(
            &copy,
            Blit {
                source: Some(bad),
                ..Default::default()
            },
        ));
    }
    let crop = image.crop(area(1, 0, 2, 1)).unwrap();
    assert_eq!(crop.get_pixels(None).unwrap(), [0, 255, 0, 255, 0, 0, 0, 0]);
    image
        .set_pixels(&[1, 2, 3, 4], Some(area(2, 0, 1, 1)))
        .unwrap();
    assert_eq!(image.get_pixel(2, 0).unwrap(), Color::rgba(1, 2, 3, 4));
    invalid(image.set_pixels(&[1, 2, 3], Some(area(2, 0, 1, 1))));

    copy.clear(WHITE).unwrap();
    copy.blit(&crop, Blit::default()).unwrap();
    assert_eq!(copy.get_pixel(0, 0).unwrap(), GREEN);
    assert_eq!(copy.get_pixel(1, 0).unwrap(), WHITE);
    let replace = Blit {
        position: (2, 1),
        source: Some(area(1, 0, 1, 1)),
        mode: BlitMode::Replace,
    };
    copy.blit(&crop, replace).unwrap();
    assert_eq!(copy.get_pixel(2, 1).unwrap(), TRANSPARENT);

    // Encoding does not need a file. Saving uses the same bytes.
    let bytes = image.encode(ImageFormat::Png).unwrap();
    let decoded = Image::mutable_from_png(window.clone(), &bytes).unwrap();
    assert_eq!(
        decoded.get_pixels(None).unwrap(),
        image.get_pixels(None).unwrap()
    );
    let folder = std::env::temp_dir().join(format!("malvado images {}", std::process::id()));
    let path = folder.join("saved.png");
    assert!(matches!(image.save(&path), Err(Error::NotFound)));
    std::fs::create_dir(&folder).unwrap();
    image.save(&path).unwrap();
    image.save(&path).unwrap();
    assert_eq!(std::fs::read(&path).unwrap(), bytes);
    invalid(image.save(folder.join("saved.jpg")));
    invalid(image.save("bad\0.png"));
    #[cfg(unix)]
    {
        use std::os::unix::fs::PermissionsExt;
        let mode = |mode| std::fs::set_permissions(&folder, PermissionsExt::from_mode(mode));
        mode(0o500).unwrap();
        // A privileged user can still write, so test only a real refusal.
        if std::fs::write(folder.join("probe"), "").is_err() {
            assert!(matches!(image.save(&path), Err(Error::Platform(_))));
            assert_eq!(std::fs::read(&path).unwrap(), bytes);
        }
        mode(0o700).unwrap();
    }
    std::fs::remove_dir_all(&folder).unwrap();

    // Images that are not mutable are valid sources outside a frame.
    let fixed = Image::from_png(window.clone(), png).unwrap();
    assert!(!fixed.is_mutable());
    invalid(fixed.clear(RED));
    invalid(fixed.get_pixel(0, 0));
    invalid(fixed.get_pixels(None));
    invalid(fixed.get_pixels(Some(area(0, 0, 1, 1))));
    assert_eq!(fixed.deep_copy().unwrap().get_pixel(0, 0).unwrap(), RED);

    let frame = window.frame(BLUE).unwrap();
    assert!(matches!(image.clear(RED), Err(Error::Busy)));
    assert!(matches!(fixed.deep_copy(), Err(Error::Busy)));
    assert_eq!(image.get_pixel(3, 1).unwrap(), RED);
    frame.image(&image, (10, 10)).unwrap();
    pixel(11, 11, GREEN);
    pixel(13, 11, RED);
    drop(frame);
    image.clear(WHITE).unwrap();
    let frame = window.frame(BLUE).unwrap();
    frame.image(&shared, (10, 10)).unwrap();
    pixel(11, 11, WHITE);
}
fn main() {
    let fixture = Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../tests/fixtures/red.png");
    mutable_images(&std::fs::read(&fixture).unwrap());
    let window = Rc::new(Window::open(160, 120, "Rust image ownership").unwrap());
    let weak = Rc::downgrade(&window);
    assert!(Image::load(window.clone(), fixture.with_file_name("missing.png")).is_err());
    assert!(matches!(
        Image::load(window.clone(), "bad\0path"),
        Err(Error::InvalidArgument)
    ));
    for (width, height, bytes) in [(0, 2, 16), (2, -1, 16), (8193, 1, 16), (2, 2, 15)] {
        assert!(matches!(
            Image::from_rgba(window.clone(), width, height, &vec![0; bytes]),
            Err(Error::InvalidArgument)
        ));
    }
    let mut png = std::fs::read(&fixture).unwrap();
    for length in 0..24 {
        assert!(Image::from_png(window.clone(), &png[..length]).is_err());
    }
    assert!(Image::from_png(window.clone(), b"not png").is_err());
    let decoded = Image::from_png(window.clone(), &png).unwrap();
    let source_palette = malvado::Palette::new(&[
        Color {
            r: 255,
            g: 0,
            b: 0,
            a: 255,
        },
        Color {
            r: 0,
            g: 255,
            b: 0,
            a: 255,
        },
    ])
    .unwrap();
    let indexed = Image::from_indexed_png(window.clone(), &png, &source_palette).unwrap();
    assert_eq!(indexed.size(), (8, 8));
    assert!(Image::from_indexed_png(window.clone(), b"not png", &source_palette).is_err());
    png.fill(0);
    assert!(Image::from_png(window.clone(), &png).is_err());
    assert_eq!(decoded.size(), (8, 8));
    let first = Image::load(window.clone(), &fixture).unwrap();
    let second = Image::load(window.clone(), &fixture).unwrap();
    assert_eq!(first.size(), (8, 8));
    drop(first);
    let data = vec![255, 0, 0, 255, 0, 0, 0, 0, 0, 255, 0, 255, 0, 0, 255, 255];
    let image = Image::from_rgba(window.clone(), 2, 2, &data).unwrap();
    drop(data);
    let game = Game::new().unwrap();
    let resource = game.resource(image).unwrap();
    let background = Color {
        r: 30,
        g: 40,
        b: 50,
        a: 255,
    };
    let frame = window.frame(background).unwrap();
    let region = Rectangle {
        x: 0,
        y: 0,
        width: 2,
        height: 2,
    };
    for bad in [
        Rectangle { x: -1, ..region },
        Rectangle { width: 3, ..region },
        Rectangle { width: 0, ..region },
    ] {
        assert!(
            frame
                .image_region(&resource, bad, Transform::default())
                .is_err()
        );
    }
    for bad in [
        Transform {
            scale: 0.0,
            ..Default::default()
        },
        Transform {
            position: (f64::NAN, 0.0),
            ..Default::default()
        },
        Transform {
            scale: f32::MAX,
            ..Default::default()
        },
    ] {
        assert!(frame.image_region(&resource, region, bad).is_err());
    }
    frame
        .image_region(
            &resource,
            region,
            Transform {
                position: (10.0, 10.0),
                scale: 10.0,
                ..Default::default()
            },
        )
        .unwrap();
    frame.image(&second, (80, 10)).unwrap();
    frame.image(&indexed, (80, 50)).unwrap();
    pixel(
        81,
        51,
        Color {
            r: 255,
            g: 0,
            b: 0,
            a: 255,
        },
    );
    frame
        .image_region(
            &indexed,
            Rectangle {
                x: 0,
                y: 0,
                width: 4,
                height: 8,
            },
            Transform {
                position: (100.0, 50.0),
                ..Default::default()
            },
        )
        .unwrap();
    pixel(
        101,
        51,
        Color {
            r: 255,
            g: 0,
            b: 0,
            a: 255,
        },
    );
    frame.image(&decoded, (80, 30)).unwrap();
    drop(decoded);
    pixel(
        81,
        31,
        Color {
            r: 255,
            g: 0,
            b: 0,
            a: 255,
        },
    );
    #[cfg(feature = "assets")]
    {
        use malvado::asset::{Format, Source, Visual};
        let copied =
            std::env::temp_dir().join(format!("malvado visual {}.data", std::process::id()));
        std::fs::copy(&fixture, &copied).unwrap();
        let source = Source::open(&copied).unwrap();
        std::fs::remove_file(&copied).unwrap();
        let Visual::Image(snapshot) = Visual::from_source(window.clone(), source, None).unwrap()
        else {
            unreachable!()
        };
        frame.image(&snapshot, (90, 30)).unwrap();
        drop(snapshot);
        pixel(
            91,
            31,
            Color {
                r: 255,
                g: 0,
                b: 0,
                a: 255,
            },
        );
        assert!(Visual::open(window.clone(), &fixture, Some(Format::Atlas)).is_err());
        assert!(
            Visual::open(
                window.clone(),
                fixture.with_file_name("atlas.json"),
                Some(Format::Png)
            )
            .is_err()
        );
        assert!(Visual::open(window.clone(), "bad\0path", None).is_err());
        assert!(Visual::open(window.clone(), fixture.with_file_name("missing"), None).is_err());
        let game = malvado::Game::with_game_dir(fixture.parent().unwrap()).unwrap();
        let Visual::Atlas(atlas_visual) = game
            .load_visual_asset(window.clone(), "atlas.json", Some(Format::Unknown))
            .unwrap()
        else {
            unreachable!()
        };
        assert_eq!(atlas_visual.metadata().len(), 2);
        drop(atlas_visual);
        let aseprite =
            Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../examples/aseprite/sheet.json");
        let Visual::Atlas(imported) = Visual::open(window.clone(), aseprite, None).unwrap() else {
            unreachable!()
        };
        assert!(!imported.metadata().is_empty());
        drop(imported);
        std::fs::write(&copied, b"unknown binary content").unwrap();
        let unknown = Source::open(&copied).unwrap();
        std::fs::remove_file(&copied).unwrap();
        assert!(Visual::from_source(window.clone(), unknown, None).is_err());

        let Visual::Fpg(fpg_visual) = Visual::open(
            window.clone(),
            fixture.with_file_name("fpg").join("bennugd-8.fpg"),
            None,
        )
        .unwrap() else {
            unreachable!()
        };
        assert_eq!(fpg_visual.len(), 2);
        drop(fpg_visual);
        let json = std::fs::read_to_string(fixture.with_file_name("atlas.json")).unwrap();
        let atlas = malvado::atlas::Atlas::parse(&json, 8, 8).unwrap();
        let wrong = Image::from_rgba(window.clone(), 1, 1, &[0; 4]).unwrap();
        assert!(matches!(
            malvado::atlas::TextureAtlas::new(
                malvado::atlas::Atlas::parse(&json, 8, 8).unwrap(),
                wrong
            ),
            Err(Error::InvalidArgument)
        ));
        let library =
            malvado::asset::Library::open(fixture.with_file_name("atlas.json"), None).unwrap();
        let textured = malvado::atlas::TextureAtlas::load(window.clone(), library).unwrap();
        assert_eq!(textured.image().size(), (8, 8));
        let temp =
            std::env::temp_dir().join(format!("malvado-texture-{}.json", std::process::id()));
        std::fs::write(&temp, json.replace("red.png", "missing-texture.png")).unwrap();
        let missing = malvado::asset::Library::open(&temp, None).unwrap();
        std::fs::remove_file(&temp).unwrap();
        assert!(malvado::atlas::TextureAtlas::load(window.clone(), missing).is_err());

        assert_eq!(
            textured.metadata().sprite(7).unwrap(),
            atlas.sprite(7).unwrap()
        );
        assert!(textured.sprite(-1).is_none());
        assert!(textured.sprite_named("RED").unwrap().is_none());
        assert!(matches!(
            textured.sprite_named("bad\0name"),
            Err(Error::InvalidArgument)
        ));
        let selected = textured.sprite_named("red").unwrap().unwrap();
        let clone = selected.clone();
        assert_eq!(selected.region(), atlas.sprite(7).unwrap().region);
        assert_eq!(
            selected.pivot(),
            (
                f64::from(atlas.sprite(7).unwrap().pivot.0),
                f64::from(atlas.sprite(7).unwrap().pivot.1)
            )
        );
        selected.shape().unwrap();
        drop(textured);
        drop(selected);
        assert!(frame.sprite(&clone, (120.0, 30.0), 0.0, 0.0).is_err());
        assert!(frame.sprite(&clone, (f64::NAN, 30.0), 1.0, 0.0).is_err());
        frame.sprite(&clone, (120.0, 30.0), 1.0, 0.0).unwrap();
        drop(clone);
        pixel(
            120,
            30,
            Color {
                r: 255,
                g: 0,
                b: 0,
                a: 255,
            },
        );
        let region = atlas.sprite(7).unwrap().region.into();
        frame
            .image_region(
                &second,
                region,
                Transform {
                    position: (100.0, 10.0),
                    ..Default::default()
                },
            )
            .unwrap();
        drop(atlas);
        pixel(
            101,
            11,
            Color {
                r: 255,
                g: 0,
                b: 0,
                a: 255,
            },
        );
    }
    #[cfg(feature = "assets")]
    {
        use malvado::asset::Visual;
        use std::io::Write;
        let bytes = std::fs::read(fixture.with_file_name("fpg").join("bennugd-8.fpg")).unwrap();
        let fpg = malvado::fpg::Fpg::parse(&bytes).unwrap();
        assert_eq!(fpg.pivot(7), Some((1, 0)));
        assert_eq!(fpg.pivot(42), Some((0, 0)));
        assert_eq!(fpg.pivot(-1), None);
        let textures = malvado::fpg::Textures::new(
            window.clone(),
            malvado::fpg::Fpg::parse(&bytes).unwrap(),
            true,
        )
        .unwrap();
        assert_eq!(textures.len(), 2);
        assert!(!textures.is_empty());
        assert_eq!(textures.at(1).unwrap().0, 42);
        assert!(textures.at(usize::MAX).is_none());
        assert!(textures.sprite(-1).is_none());
        assert!(matches!(
            textures.metadata(),
            malvado::asset::Metadata::Fpg(_)
        ));
        let opaque = malvado::fpg::Textures::new(
            window.clone(),
            malvado::fpg::Fpg::parse(&bytes).unwrap(),
            false,
        )
        .unwrap();
        frame
            .sprite(&opaque.sprite(7).unwrap(), (151.0, 50.0), 1.0, 0.0)
            .unwrap();
        drop(opaque);
        pixel(
            150,
            50,
            Color {
                r: 0,
                g: 0,
                b: 0,
                a: 255,
            },
        );
        let selected = textures.sprite(7).unwrap();
        assert_eq!(selected.pivot(), (1.0, 0.0));
        selected.shape().unwrap();
        drop(textures);
        frame.sprite(&selected, (131.0, 50.0), 1.0, 0.0).unwrap();
        drop(selected);
        pixel(
            131,
            50,
            Color {
                r: 252,
                g: 0,
                b: 0,
                a: 255,
            },
        );
        let dir =
            std::env::temp_dir().join(format!("malvado manifest textures {}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let path = dir.join("library.json");
        std::fs::write(&path, fpg.json(true).unwrap()).unwrap();
        for index in 0..fpg.len() {
            let id = fpg.at(index).unwrap().info.id;
            std::fs::write(dir.join(format!("{id}.png")), fpg.png(id, true).unwrap()).unwrap();
        }
        let library = malvado::asset::Library::open(&path, None).unwrap();
        let converted = malvado::fpg::Textures::load(window.clone(), library).unwrap();
        let Visual::Fpg(visual) = Visual::open(window.clone(), &path, None).unwrap() else {
            unreachable!()
        };
        assert_eq!(visual.len(), 2);
        let selected_visual = visual.sprite(7).unwrap();
        drop(visual);
        frame
            .sprite(&selected_visual, (136.0, 50.0), 1.0, 0.0)
            .unwrap();
        drop(selected_visual);

        assert_eq!(converted.len(), 2);
        let malvado::asset::Metadata::Manifest(metadata) = converted.metadata() else {
            unreachable!()
        };
        assert_eq!(metadata.pivot(7), Some((1, 0)));
        assert_eq!(metadata.pivot(42), Some((0, 0)));
        assert_eq!(metadata.pivot(-1), None);
        let selected = converted.at(0).unwrap().1;
        drop(converted);
        // A partial load must release its first image when a later file fails.
        std::fs::remove_file(dir.join("42.png")).unwrap();
        let library = malvado::asset::Library::open(&path, None).unwrap();
        assert!(malvado::fpg::Textures::load(window.clone(), library).is_err());
        std::fs::copy(&fixture, dir.join("7.png")).unwrap();
        let library = malvado::asset::Library::open(&path, None).unwrap();
        // The selected sprite still retains its cached image. Release it before
        // checking a replacement file at the same native cache path.
        frame.sprite(&selected, (141.0, 50.0), 1.0, 0.0).unwrap();
        drop(selected);
        // A distinct path avoids intentionally retained frame cache references.
        let wrong = dir.join("wrong");
        std::fs::create_dir_all(&wrong).unwrap();
        std::fs::copy(&fixture, wrong.join("7.png")).unwrap();
        std::fs::write(wrong.join("library.json"), fpg.json(true).unwrap()).unwrap();
        let bad = malvado::asset::Library::open(wrong.join("library.json"), None).unwrap();
        assert!(matches!(
            malvado::fpg::Textures::load(window.clone(), bad),
            Err(Error::InvalidArgument)
        ));
        drop(library);
        std::fs::remove_dir_all(dir).unwrap();
        pixel(
            141,
            50,
            Color {
                r: 252,
                g: 0,
                b: 0,
                a: 255,
            },
        );
        let image = fpg.image(window.clone(), 7, true).unwrap();
        let png = fpg.png(7, true).unwrap();
        let nonce = std::time::SystemTime::now()
            .duration_since(std::time::UNIX_EPOCH)
            .unwrap()
            .as_nanos();
        let path =
            std::env::temp_dir().join(format!("malvado-fpg-{}-{nonce}.png", std::process::id()));
        let mut file = std::fs::OpenOptions::new()
            .write(true)
            .create_new(true)
            .open(&path)
            .unwrap();
        file.write_all(&png).unwrap();
        drop(file);
        let exported = Image::load(window.clone(), &path).unwrap();
        std::fs::remove_file(path).unwrap();
        drop(fpg); // Both GPU images are independent of the source library.
        let region = Rectangle {
            x: 0,
            y: 0,
            width: 2,
            height: 2,
        };
        frame
            .image_region(
                &image,
                region,
                Transform {
                    position: (120.0, 10.0),
                    scale: 10.0,
                    ..Default::default()
                },
            )
            .unwrap();
        frame
            .image_region(
                &exported,
                region,
                Transform {
                    position: (120.0, 50.0),
                    scale: 10.0,
                    ..Default::default()
                },
            )
            .unwrap();
        drop(image);
        drop(exported);
        pixel(125, 15, background);
        pixel(
            135,
            15,
            Color {
                r: 252,
                g: 0,
                b: 0,
                a: 255,
            },
        );
        pixel(125, 55, background);
        pixel(
            135,
            55,
            Color {
                r: 252,
                g: 0,
                b: 0,
                a: 255,
            },
        );
    }
    // Queued references survive both resource/context cleanup and caller drops.
    drop(resource);
    drop(game);
    drop(second);
    pixel(
        15,
        15,
        Color {
            r: 255,
            g: 0,
            b: 0,
            a: 255,
        },
    );
    pixel(25, 15, background);
    pixel(
        15,
        25,
        Color {
            r: 0,
            g: 255,
            b: 0,
            a: 255,
        },
    );
    pixel(
        25,
        25,
        Color {
            r: 0,
            g: 0,
            b: 255,
            a: 255,
        },
    );
    pixel(
        81,
        11,
        Color {
            r: 255,
            g: 0,
            b: 0,
            a: 255,
        },
    );
    drop(frame);
    drop(indexed);
    drop(source_palette);
    assert_eq!(Rc::strong_count(&window), 1);
    let pending = Image::from_rgba(window.clone(), 1, 1, &[255, 0, 0, 255]).unwrap();
    let slot = Rc::new(RefCell::new(None));
    let process_slot = slot.clone();
    let mut game = Game::new().unwrap();
    let handle = game
        .spawn(move |process| async move {
            *process_slot.borrow_mut() = Some(process.resource(pending)?);
            process.frame().await;
            Ok(())
        })
        .unwrap();
    game.tick().unwrap();
    let resource = slot.borrow_mut().take().unwrap();
    let frame = window.frame(background).unwrap();
    frame
        .image_region(
            &resource,
            Rectangle {
                x: 0,
                y: 0,
                width: 1,
                height: 1,
            },
            Transform {
                position: (10.0, 50.0),
                scale: 20.0,
                ..Default::default()
            },
        )
        .unwrap();
    drop(resource);
    assert!(handle.kill().unwrap());
    assert_eq!(game.process_count(), 0);
    pixel(
        15,
        55,
        Color {
            r: 255,
            g: 0,
            b: 0,
            a: 255,
        },
    );
    drop(frame);
    drop(game);
    assert_eq!(Rc::strong_count(&window), 1);
    // Stored commands retain the image and window independently of caller values.
    let retained_engine = Game::new().unwrap();
    let actor = retained_engine
        .spawn(|p| async move {
            loop {
                p.frame().await;
            }
        })
        .unwrap();
    let image = Image::from_rgba(window.clone(), 1, 1, &[0, 255, 0, 255]).unwrap();
    let area = Rectangle {
        x: 0,
        y: 0,
        width: 1,
        height: 1,
    };
    assert_eq!(
        actor.draw_image_region(&image, Rectangle { width: 2, ..area }, Transform::default()),
        Err(Error::InvalidArgument)
    );
    assert_eq!(actor.draw_count().unwrap(), 0);
    actor
        .draw_box(
            (10, 10),
            (10, 10),
            true,
            Color {
                r: 255,
                g: 0,
                b: 0,
                a: 255,
            },
        )
        .unwrap();
    actor
        .draw_image_region(
            &image,
            area,
            Transform {
                position: (12.0, 12.0),
                scale: 4.0,
                ..Default::default()
            },
        )
        .unwrap();
    drop(image);
    let frame = window.frame(background).unwrap();
    frame.process_graphics(&retained_engine).unwrap();
    pixel(
        11,
        11,
        Color {
            r: 255,
            g: 0,
            b: 0,
            a: 255,
        },
    );
    pixel(
        13,
        13,
        Color {
            r: 0,
            g: 255,
            b: 0,
            a: 255,
        },
    );
    drop(frame);
    drop(window);
    assert!(weak.upgrade().is_some());
    actor.clear_draw_commands().unwrap();
    assert!(weak.upgrade().is_none());
    drop(retained_engine);
    let window = Rc::new(Window::open(160, 120, "after command owner drop").unwrap());
    let weak = Rc::downgrade(&window);
    let image = Image::from_rgba(window.clone(), 1, 1, &[255, 0, 0, 255]).unwrap();
    let cloned = image.clone();
    drop(image);
    drop(window);
    assert!(weak.upgrade().is_some());
    assert!(matches!(
        Window::open(32, 32, "retained window"),
        Err(Error::Busy)
    ));
    assert_eq!(cloned.size(), (1, 1));
    drop(cloned);
    assert!(weak.upgrade().is_none());
    drop(Window::open(32, 32, "after final image drop").unwrap());
}
