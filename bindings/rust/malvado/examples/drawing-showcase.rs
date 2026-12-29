// Malvado 2; SPDX-License-Identifier: Apache-2.0
use malvado::prelude::*;

const GRAY: Color = Color::rgb(128, 128, 128);
const SEE_THROUGH_RED: Color = Color::rgba(255, 0, 0, 128);
const SEE_THROUGH_CYAN: Color = Color::rgba(0, 255, 255, 128);

const LABELS: [&str; 12] = [
    "Points and lines",
    "Rounded rectangles",
    "Circle and ellipse",
    "Triangles",
    "Concave polygon",
    "Open and closed lines",
    "One command, one layer",
    "Two commands blend",
    "Clockwise is positive",
    "Sectors",
    "Quadratic Bezier",
    "Cubic Bezier",
];
const ARROW: [(i32, i32); 7] = [
    (20, 200),
    (80, 200),
    (80, 170),
    (140, 215),
    (80, 260),
    (80, 230),
    (20, 230),
];
const ZIGZAG: [(i32, i32); 6] = [
    (180, 200),
    (200, 170),
    (220, 200),
    (240, 170),
    (260, 200),
    (280, 170),
];
const LOOP: [(i32, i32); 3] = [(190, 220), (290, 220), (240, 265)];
const CROSSING: [(i32, i32); 4] = [(345, 170), (455, 260), (455, 170), (345, 260)];
const QUADRATIC: [(i32, i32); 3] = [(340, 400), (400, 300), (460, 400)];
const CUBIC: [(i32, i32); 4] = [(500, 400), (500, 310), (620, 410), (620, 320)];

async fn showcase(p: ProcessContext) -> Result<(), Error> {
    loop {
        for (label, i) in LABELS.iter().zip(0..) {
            p.draw_text(label, (20 + i % 4 * 160, 130 + i / 4 * 150), 10, WHITE)?;
        }

        for i in 0..10 {
            p.draw_point((20 + i * 12, 20), WHITE)?;
        }
        p.draw_line((20, 40), (140, 40), 1.0, WHITE)?;
        p.draw_line((20, 60), (140, 60), 4.0, WHITE)?;
        p.draw_line((20, 85), (140, 105), 8.0, CYAN)?;

        p.draw_rect((180, 15), (120, 45), 12.0, Style::Fill, BLUE)?;
        p.draw_rect((180, 75), (120, 40), 12.0, Style::Stroke(5.0), CYAN)?;

        p.draw_circle_styled((365, 65), 30, Style::Stroke(6.0), ORANGE)?;
        p.draw_ellipse((435, 65), (40, 16), 60.0, Style::Fill, GREEN)?;

        p.draw_triangle([(495, 110), (530, 20), (565, 110)], Style::Fill, RED)?;
        p.draw_triangle(
            [(575, 20), (625, 20), (600, 110)],
            Style::Stroke(4.0),
            WHITE,
        )?;

        p.draw_polygon(&ARROW, Style::Fill, ORANGE)?;
        p.draw_polygon(&ARROW, Style::Stroke(3.0), WHITE)?;

        p.draw_polyline(&ZIGZAG, false, 3.0, CYAN)?;
        p.draw_polyline(&LOOP, true, 6.0, GREEN)?;

        // The line has the same see-through color where it crosses itself.
        p.draw_box((340, 205), (120, 20), true, WHITE)?;
        p.draw_polyline(&CROSSING, false, 14.0, SEE_THROUGH_RED)?;

        // These are two commands, so the second circle blends with the first.
        p.draw_circle((535, 215), 35, true, SEE_THROUGH_CYAN)?;
        p.draw_circle((585, 215), 35, true, SEE_THROUGH_CYAN)?;

        // Angle 0 points right. A positive sweep is clockwise.
        p.draw_arc((80, 360), 40, (0.0, 120.0), 8.0, CYAN)?;
        p.draw_arc((80, 360), 40, (0.0, -120.0), 8.0, ORANGE)?;

        p.draw_sector((240, 360), 45, (-90.0, 270.0), Style::Fill, GREEN)?;
        p.draw_sector((240, 360), 45, (180.0, 90.0), Style::Stroke(3.0), WHITE)?;

        // The thin gray lines show the control points.
        p.draw_polyline(&QUADRATIC, false, 1.0, GRAY)?;
        p.draw_bezier(&QUADRATIC, 6.0, CYAN)?;
        p.draw_polyline(&CUBIC, false, 1.0, GRAY)?;
        p.draw_bezier(&CUBIC, 6.0, ORANGE)?;
        p.frame().await;
    }
}

fn main() -> Result<(), Error> {
    let game = Game::windowed(640, 450, "Drawing showcase")?;
    game.spawn(showcase)?;
    game.run()
}
