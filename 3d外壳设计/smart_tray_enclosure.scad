// Smart tray enclosure, parameterized for OpenSCAD.
// Units: millimeters.
//
// Export examples:
//   openscad -o bottom_case.stl -D 'part="bottom_case"' smart_tray_enclosure.scad
//   openscad -o top_lid.stl -D 'part="top_lid"' smart_tray_enclosure.scad
//   openscad -o screen_clamp.stl -D 'part="screen_clamp"' smart_tray_enclosure.scad
//   openscad -o camera_post.stl -D 'part="camera_post"' smart_tray_enclosure.scad
//   openscad -o camera_cradle.stl -D 'part="camera_cradle"' smart_tray_enclosure.scad

$fn = 48;

part = "assembly";

// Main measured modules.
load_l = 116.08;
load_w = 98.35;
load_h = 24.10;

screen_w = 44.40;
screen_h = 27.40;

camera_w = 70.20;
camera_h = 19.20;

// Print and hardware assumptions.
wall = 3.00;
floor_t = 3.00;
lid_t = 3.00;
corner_r = 5.00;
side_margin = 8.00;
front_margin = 8.00;
rear_margin = 24.00; // Wider rear deck for the camera post.
module_gap = 8.00;

// Cutouts are exact by default. Add 0.10-0.30 mm only after printer calibration
// if a module is too tight.
load_clearance = 0.00;
screen_clearance = 0.00;
camera_clearance = 0.90;

// M3 x 4 x 4 heat-set inserts.
m3_clearance_d = 3.30;
insert_hole_d = 4.05;   // Tune to 3.8-4.1 depending on filament/printer.
insert_depth = 4.40;
boss_d = 8.00;

body_inner_h = load_h + 4.00;
body_h = floor_t + body_inner_h;
body_l = load_l + screen_w + module_gap + 2 * side_margin + 2 * wall;
body_w = max(load_w, screen_h) + front_margin + rear_margin + 2 * wall;

load_center_x = -body_l / 2 + wall + side_margin + load_l / 2;
load_center_y = -body_w / 2 + wall + front_margin + load_w / 2;

screen_center_x = load_center_x + load_l / 2 + module_gap + screen_w / 2;
screen_center_y = -body_w / 2 + wall + front_margin + screen_h / 2 + 8;

post_center_x = load_center_x;
post_center_y = body_w / 2 - wall - 10;

post_w = 22;
post_d = 18;
post_h = 75;
post_foot_w = 48;
post_foot_d = 22;
post_foot_t = 5;
post_foot_screw_xspan = 28;
post_top_screw_xspan = 16;

screen_boss_h = 6;
screen_clamp_t = 2.50;
screen_clamp_outer_w = screen_w + 12;
screen_clamp_outer_h = screen_h + 26;
screen_clamp_screw_span = screen_h + 14;

function case_screw_positions() = [
  [-body_l / 2 + 10, -body_w / 2 + 5.5],
  [0,                 -body_w / 2 + 5.5],
  [ body_l / 2 - 10, -body_w / 2 + 5.5],
  [-body_l / 2 + 10,  body_w / 2 - 5.5],
  [0,                  body_w / 2 - 5.5],
  [ body_l / 2 - 10,  body_w / 2 - 5.5]
];

function post_foot_screw_positions() = [
  [post_center_x - post_foot_screw_xspan / 2, post_center_y],
  [post_center_x + post_foot_screw_xspan / 2, post_center_y]
];

function screen_clamp_screw_positions_abs() = [
  [screen_center_x, screen_center_y - screen_clamp_screw_span / 2],
  [screen_center_x, screen_center_y + screen_clamp_screw_span / 2]
];

module rounded_rect_2d(size, r) {
  if (r <= 0) {
    square(size, center = true);
  } else {
    offset(r = r)
      square([size[0] - 2 * r, size[1] - 2 * r], center = true);
  }
}

module rounded_box(size, r) {
  linear_extrude(height = size[2])
    rounded_rect_2d([size[0], size[1]], r);
}

module block_at(x, y, z, size) {
  translate([x, y, z + size[2] / 2])
    cube(size, center = true);
}

module through_hole(d, h) {
  translate([0, 0, -0.10])
    cylinder(d = d, h = h + 0.20);
}

module boss_with_top_insert(h, outer_d = boss_d) {
  difference() {
    cylinder(d = outer_d, h = h);
    translate([0, 0, h - insert_depth + 0.01])
      cylinder(d = insert_hole_d, h = insert_depth + 0.20);
  }
}

module boss_with_bottom_insert(h, outer_d = boss_d) {
  difference() {
    cylinder(d = outer_d, h = h);
    translate([0, 0, -0.01])
      cylinder(d = insert_hole_d, h = insert_depth + 0.20);
  }
}

module bottom_shell() {
  difference() {
    rounded_box([body_l, body_w, body_h], corner_r);

    translate([0, 0, floor_t])
      linear_extrude(height = body_h - floor_t + 0.30)
        rounded_rect_2d([body_l - 2 * wall, body_w - 2 * wall],
                        max(corner_r - wall, 0.20));
  }
}

module load_locator_tabs() {
  loc_l = load_l + 2 * load_clearance;
  loc_w = load_w + 2 * load_clearance;
  tab_t = 2.20;
  tab_h = 5.00;
  seg_l = 34.00;

  // These are low locating stops only. They must not touch any moving
  // weighing plate or bridge.
  block_at(load_center_x - loc_l / 2 + seg_l / 2, load_center_y + loc_w / 2 + tab_t / 2,
           floor_t, [seg_l, tab_t, tab_h]);
  block_at(load_center_x + loc_l / 2 - seg_l / 2, load_center_y + loc_w / 2 + tab_t / 2,
           floor_t, [seg_l, tab_t, tab_h]);
  block_at(load_center_x - loc_l / 2 + seg_l / 2, load_center_y - loc_w / 2 - tab_t / 2,
           floor_t, [seg_l, tab_t, tab_h]);
  block_at(load_center_x + loc_l / 2 - seg_l / 2, load_center_y - loc_w / 2 - tab_t / 2,
           floor_t, [seg_l, tab_t, tab_h]);

  block_at(load_center_x - loc_l / 2 - tab_t / 2, load_center_y,
           floor_t, [tab_t, 28, tab_h]);
  block_at(load_center_x + loc_l / 2 + tab_t / 2, load_center_y,
           floor_t, [tab_t, 28, tab_h]);
}

module bottom_case() {
  union() {
    bottom_shell();

    for (p = case_screw_positions()) {
      translate([p[0], p[1], floor_t])
        boss_with_top_insert(body_h - floor_t, boss_d);
    }

    load_locator_tabs();
  }
}

module top_lid() {
  difference() {
    union() {
      rounded_box([body_l, body_w, lid_t], corner_r);

      // Two underside bosses for the optional screen retaining frame.
      for (p = screen_clamp_screw_positions_abs()) {
        translate([p[0], p[1], -screen_boss_h])
          boss_with_bottom_insert(screen_boss_h, boss_d);
      }
    }

    // Clearance around the weighing module. Keep this gap open so the shell
    // never rubs the measured load path.
    translate([load_center_x, load_center_y, lid_t / 2])
      cube([load_l + 2 * load_clearance,
            load_w + 2 * load_clearance,
            lid_t + 0.50], center = true);

    // Single rectangular screen/button-module opening.
    translate([screen_center_x, screen_center_y, lid_t / 2])
      cube([screen_w + 2 * screen_clearance,
            screen_h + 2 * screen_clearance,
            lid_t + 0.50], center = true);

    for (p = case_screw_positions()) {
      translate([p[0], p[1], 0])
        through_hole(m3_clearance_d, lid_t);
    }

    for (p = post_foot_screw_positions()) {
      translate([p[0], p[1], 0])
        through_hole(m3_clearance_d, lid_t);
    }
  }
}

module screen_clamp() {
  difference() {
    rounded_box([screen_clamp_outer_w, screen_clamp_outer_h, screen_clamp_t], 2);

    translate([0, 0, screen_clamp_t / 2])
      cube([screen_w + 2 * screen_clearance,
            screen_h + 2 * screen_clearance,
            screen_clamp_t + 0.20], center = true);

    for (y = [-screen_clamp_screw_span / 2, screen_clamp_screw_span / 2]) {
      translate([0, y, 0])
        through_hole(m3_clearance_d, screen_clamp_t);
    }
  }
}

module camera_post() {
  difference() {
    union() {
      rounded_box([post_foot_w, post_foot_d, post_foot_t], 3);
      translate([0, 0, post_foot_t])
        rounded_box([post_w, post_d, post_h], 3);
    }

    // Inserts in the foot, installed from the bottom. Screws come up through
    // the top lid into these inserts.
    for (x = [-post_foot_screw_xspan / 2, post_foot_screw_xspan / 2]) {
      translate([x, 0, -0.01])
        cylinder(d = insert_hole_d, h = insert_depth + 0.20);
    }

    // Inserts in the top face. The camera cradle is screwed down from above.
    for (x = [-post_top_screw_xspan / 2, post_top_screw_xspan / 2]) {
      translate([x, 0, post_foot_t + post_h - insert_depth + 0.01])
        cylinder(d = insert_hole_d, h = insert_depth + 0.30);
    }

    // Rear wire relief.
    translate([0, post_d / 2, post_foot_t + post_h / 2])
      cube([8, post_d + 0.80, post_h - 16], center = true);
  }
}

module camera_cradle() {
  inner_w = camera_w + 2 * camera_clearance;
  inner_d = camera_h + 2 * camera_clearance;
  outer_w = inner_w + 8;
  outer_d = inner_d + 8;
  base_t = 3;
  lip_t = 2.20;
  lip_h = 3.00;

  difference() {
    union() {
      rounded_box([outer_w, outer_d, base_t], 2);

      // Low retaining lips. The camera's black component side faces upward.
      block_at(0, outer_d / 2 - lip_t / 2, base_t,
               [outer_w, lip_t, lip_h]);
      block_at(0, -outer_d / 2 + lip_t / 2, base_t,
               [outer_w, lip_t, lip_h]);
      block_at(-outer_w / 2 + lip_t / 2, 0, base_t,
               [lip_t, outer_d, lip_h]);
      block_at(outer_w / 2 - lip_t / 2, 0, base_t,
               [lip_t, outer_d, lip_h]);
    }

    // Two M3 clearance holes down into the top inserts in the post.
    for (x = [-post_top_screw_xspan / 2, post_top_screw_xspan / 2]) {
      translate([x, 0, 0])
        through_hole(m3_clearance_d, base_t);
    }

    // Cable notch in the rear lip.
    translate([0, outer_d / 2 - lip_t / 2, base_t + lip_h / 2])
      cube([12, lip_t + 0.80, lip_h + 0.20], center = true);
  }
}

module camera_placeholder() {
  color([0.02, 0.02, 0.02, 0.85])
    translate([0, 0, 3.80])
      cube([camera_w, camera_h, 1.20], center = true);
}

module load_placeholder() {
  color([0.3, 0.3, 0.3, 0.35])
    translate([load_center_x, load_center_y, floor_t + load_h / 2])
      cube([load_l, load_w, load_h], center = true);
}

module screen_placeholder() {
  color([0.02, 0.02, 0.02, 0.80])
    translate([screen_center_x, screen_center_y, body_h + lid_t + 0.80])
      cube([screen_w, screen_h, 1.20], center = true);
}

module assembly() {
  color([0.78, 0.78, 0.74])
    bottom_case();

  translate([0, 0, body_h + 0.20])
    color([0.88, 0.88, 0.84])
      top_lid();

  load_placeholder();
  screen_placeholder();

  translate([post_center_x, post_center_y, body_h + lid_t + 0.20])
    color([0.80, 0.82, 0.86])
      camera_post();

  translate([post_center_x,
             post_center_y,
             body_h + lid_t + post_foot_t + post_h + 0.20])
    color([0.80, 0.82, 0.86])
      camera_cradle();

  translate([post_center_x,
             post_center_y,
             body_h + lid_t + post_foot_t + post_h + 0.20])
      camera_placeholder();
}

if (part == "bottom_case") {
  bottom_case();
} else if (part == "top_lid") {
  top_lid();
} else if (part == "screen_clamp") {
  screen_clamp();
} else if (part == "camera_post") {
  camera_post();
} else if (part == "camera_cradle") {
  camera_cradle();
} else {
  assembly();
}
