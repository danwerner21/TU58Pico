// TU58 emulator desktop case. All sizes in millimetres.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Measure your own boards and display, then change the numbers below.
// Axes: x = left to right seen from the front, y = front to back, z = up.
//
// Pick one part to export, or "assembly" / "exploded" to look at it.
part = "assembly"; // [assembly, exploded, base, cover, bezel, buttons, coupon, clash]
pair = 1;          // which two parts "clash" compares, 1 to 6

/* [Case] */
w = 150;            // outside width
d = 96;             // outside depth, without the bezel
h = 68;             // outside height
wall = 2.4;
gap = 0.3;          // play between parts
bezel_t = 4;        // thickness of the front

/* [Main board] */
pcb_w = 120;
pcb_d = 90;
pcb_t = 1.6;
pcb_x = 15;         // left edge of the board
pcb_y = 0.6;        // front edge, behind the bezel
standoff = 9;       // height of the posts under the board
holes = [[5, 8], [115, 8], [5, 85], [115, 85]]; // from the front left corner of the board

/* [SD card socket, on the main board] */
sd_x = 95;          // centre of the socket, from the left edge of the board
sd_z = 1.3;         // centre of the card above the top of the board (DM1B)
sd_w = 25.4;        // slot, card is 24 x 2.1
sd_h = 3.4;

/* [Front panel board] */
fp_x = 10;          // left edge
fp_w = 78;
fp_h = 42;
fp_z = 17;          // bottom edge
fp_t = 1.6;
fp_gap = 14.3;       // back of the bezel to the front of this board
fp_holes = [[3.5, 3.5], [74, 3.5], [3.5, 38], [74, 38]];
btn_x = [13, 26, 39, 52, 65];   // button centres on this board
btn_z = 8;
btn_d = 8;
sw_h = 13;          // height of the switches, board to tip of the stem

/* [Display module, on the front panel board] */
lcd_x = 39;         // centre of the picture on this board
lcd_z = 26;
lcd_w = 21.7;       // visible picture
lcd_h = 10.8;
lcd_edge = 0.6;     // window margin on each side
mod_w = 30;         // module board
mod_h = 24;
mod_x = -16.5;      // left edge of the module from the centre of the picture
mod_y = 13.8;       // front of the glass above the panel board: 8.5 socket + 2.5 + 2.8

/* [Back] */
de9 = true;         // opening for the RS-232 socket
de9_x = 108;        // centre, from the left edge of the case
de9_z = 6.5;        // centre above the top of the board
cable_x = 72;       // opening for the 4-wire TTL cable
usb_x = 42;         // USB socket of the Pico
usb_z = 11.5;       // centre above the top of the board (Pico in sockets)

/* [Colour] */
shell_c = [0.86, 0.82, 0.72];
black_c = [0.13, 0.12, 0.13];
$fn = 40;

pcb_top = wall + standoff + pcb_t;
mouth_x = pcb_x + sd_x;
mouth_z = pcb_top + sd_z;
split = pcb_top;                       // height of the base's side walls

module rbox(x, y, z, r) {           // box with rounded upright edges
    linear_extrude(z) offset(r) offset(-r) square([x, y]);
}
module tube(od, id, z) { difference() { cylinder(d = od, h = z); translate([0, 0, 1.2]) cylinder(d = id, h = z); } }

// Self-tapping M3 screws throughout: 2.6 mm holes in plastic.
cover_posts = [[8, d - 9], [w - 8, d - 9], [6.5, 26], [w - 6.5, 26]];

module base() {
    difference() {
        union() {
            rbox(w, d, wall, 3);
            difference() {
                rbox(w, d, split, 3);
                translate([wall, -1, wall]) cube([w - 2 * wall, d - wall + 1, split]);
            }
            for (p = holes) translate([pcb_x + p[0], pcb_y + p[1], 0]) tube(7, 2.6, wall + standoff);
            // tabs that hold the bezel
            for (x = [w * 0.09, w * 0.5, w * 0.91]) translate([x - 6, 0.2, 0]) cube([12, 4, 7.5]);
        }
        for (x = [w * 0.09, w * 0.5, w * 0.91]) translate([x, -1, 4.8]) rotate([-90, 0, 0]) cylinder(d = 2.6, h = 8);
        for (p = cover_posts) translate([p[0], p[1], -1]) { cylinder(d = 3.4, h = 20); cylinder(d = 6.5, h = 2.2); }
        // cooling slots under the board
        for (i = [0:7]) translate([w / 2 - 38.5 + i * 11, 38, -1]) rbox(3, 34, 9, 1.4);
    }
}

// The openings run down to the edge of the cover, so that it can be lowered
// over connectors that stick out of the back.
module back_openings() {
    if (de9) slot(de9_x, 32.5, de9_z + 7);
    slot(cable_x, 14, 9);
    slot(usb_x, 13, usb_z + 4.5);
}
module slot(x, sw, top) translate([x - sw / 2, d - 8, split - 4]) cube([sw, 12, pcb_top + top - split + 4]);

module cover() {
    difference() {
        union() {
            difference() {
                rbox(w, d, h, 3);
                translate([wall, -1, -1]) cube([w - 2 * wall, d - wall + 1, h - wall + 1]);
                translate([-1, -1, -1]) cube([w + 2, d + 2, split + gap + 1]);
            }
            // lip inside the base
            difference() {
                union() {
                    translate([wall + gap, 6, split - 3]) cube([w - 2 * wall - 2 * gap, d - wall - gap - 6, 6]);
                    translate([wall - 0.5, 6, split + gap]) cube([w - 2 * wall + 1, d - wall - 5.5, 6]);  // joins the walls
                }
                translate([2 * wall, -1, 0]) cube([w - 4 * wall, d - 2 * wall + 1, h]);
            }
            intersection() {
                translate([0.5, 0, 0]) cube([w - 1, d - 0.5, h - 1]);
                for (p = cover_posts) translate([p[0], p[1], wall + 0.2]) cylinder(d = 8, h = h - wall - 1);
            }
            for (x = [w * 0.12, w * 0.88]) translate([x - 6, 0.2, h - 8]) cube([12, 4, 7]);
        }
        for (p = cover_posts) translate([p[0], p[1], -1]) cylinder(d = 2.6, h = 26);
        for (x = [w * 0.12, w * 0.88]) translate([x, -1, h - 5]) rotate([-90, 0, 0]) cylinder(d = 2.6, h = 8);
        // vents across the top and rear
        for (i = [0:9]) translate([w / 2 - 45, d - 62 + i * 5, h - wall - 1]) cube([90, 2.2, 5]);
        // groove that lines the sides, like a rack drawer
        for (x = [-1, w - 0.7]) translate([x, 8, h - 14]) cube([1.7, d - 16, 1.4]);
        back_openings();
    }
}

// Front, seen from the front. Lies in y = -bezel_t to 0.
module bezel() {
    difference() {
        union() {
            translate([0, 0, 0]) rotate([90, 0, 0]) rbox(w, h, bezel_t, 3);
            // posts for the front panel board
            for (p = fp_holes) translate([fp_x + p[0], -0.1, fp_z + p[1]]) rotate([-90, 0, 0]) cylinder(d = 6.5, h = fp_gap + 0.1);
        }
        // raised-frame look around the display
        translate([fp_x + lcd_x, -bezel_t, fp_z + lcd_z]) {
            cube([lcd_w + 14, 1.6, lcd_h + 7], center = true);
            hull() {
                cube([lcd_w + 2 * lcd_edge + 3, 0.1 + 1.6, lcd_h + 2 * lcd_edge + 3], center = true);
                translate([0, bezel_t + 0.2, 0]) cube([lcd_w + 2 * lcd_edge, 0.1, lcd_h + 2 * lcd_edge], center = true);
            }
        }
        for (x = btn_x) translate([fp_x + x, 1, fp_z + btn_z]) rotate([90, 0, 0]) cylinder(d = btn_d + 0.6, h = bezel_t + 2);
        for (p = fp_holes) translate([fp_x + p[0], -1.8, fp_z + p[1]]) rotate([-90, 0, 0]) cylinder(d = 2.6, h = fp_gap + 5);
        // cartridge mouth around the SD slot
        hull() {
            translate([mouth_x, -bezel_t, mouth_z + 5]) cube([48, 0.1, 25], center = true);
            translate([mouth_x, -bezel_t + 2.2, mouth_z + 5]) cube([44, 0.1, 21], center = true);
        }
        translate([mouth_x, 0, mouth_z]) cube([sd_w, 3 * bezel_t, sd_h], center = true);
        // finger notch
        translate([mouth_x, -bezel_t - 0.5, mouth_z]) rotate([-90, 0, 0]) cylinder(d = 17, h = bezel_t - 1);
        // colour stripes, painted or filled
        for (i = [0:2]) translate([-1, -bezel_t - 1, h - 10 - i * 2.4]) cube([w + 2, 1.6, 1.4]);
        labels(-bezel_t + 0.6);
        // screws into base and cover
        for (x = [w * 0.09, w * 0.5, w * 0.91]) screw(x, 4.8);
        for (x = [w * 0.12, w * 0.88]) screw(x, h - 5);
    }
}
module screw(x, z) translate([x, -bezel_t - 1, z]) rotate([-90, 0, 0]) { cylinder(d = 3.4, h = 10); cylinder(d = 6.2, h = 3); }
module labels(y) {
    label("TU58", mouth_x, mouth_z + 23.5, 7, y);
    for (i = [0:4]) label(["DD0", "DD1", "UP", "DOWN", "ENTER"][i], fp_x + btn_x[i], fp_z + btn_z - 8.7, 2.5, y);
}
module label(t, x, z, s, y)
    translate([x, y, z]) rotate([90, 0, 0]) linear_extrude(2) text(t, size = s, font = "Liberation Sans:style=Bold", halign = "center");

// Cap: goes in from behind the bezel, its collar keeps it there, and it sits
// on the stem of the switch.
grip = 1.8;                         // depth of the hole for the stem
tip = fp_gap - sw_h;                // back of the bezel to the tip of the stem
module button() {
    difference() {
        union() {
            cylinder(d = btn_d, h = grip + tip + bezel_t + 1.6);
            cylinder(d = btn_d + 2.6, h = grip + tip - 0.5);
        }
        translate([0, 0, -0.1]) cylinder(d = 3.8, h = grip + 0.1);
    }
}

module boards() {                   // stand-ins, to check that things fit
    color([0.1, 0.35, 0.2]) translate([pcb_x, pcb_y, pcb_top - pcb_t]) cube([pcb_w, pcb_d, pcb_t]);
    color("silver") translate([mouth_x - 14.35, pcb_y + 1, pcb_top]) cube([28, 29.9, 2.9]);
    color([0.2, 0.3, 0.8]) translate([mouth_x - 12, pcb_y + 1 - 6, mouth_z - 1.05]) cube([24, 32, 2.1]);
    color([0.1, 0.5, 0.3]) translate([usb_x - 10.5, pcb_y + pcb_d - 51.6, pcb_top + 8.5]) cube([21, 51, 1.6]);
    color("silver") translate([usb_x - 4, pcb_y + pcb_d - 6, usb_z + pcb_top - 1.4]) cube([8, 6.7, 2.8]);
    if (de9) color("silver") { translate([de9_x - 15.4, pcb_y + pcb_d - 9.3, pcb_top]) cube([30.8, 12.7, 12.5]); translate([de9_x - 8.2, pcb_y + pcb_d, pcb_top + 1.5]) cube([16.4, 9.6, 9.5]); }
    color([0.2, 0.2, 0.2]) translate([cable_x - 5.1, pcb_y + pcb_d - 6, pcb_top + 0.3]) cube([10.2, 14, 2.5]);
    color([0.1, 0.35, 0.2]) translate([fp_x, fp_gap, fp_z]) cube([fp_w, fp_t, fp_h]);
    color([0.05, 0.05, 0.08]) translate([fp_x + lcd_x - 15.7, fp_gap - mod_y, fp_z + lcd_z - 6.9]) cube([28.5, 1.4, 13.8]);
    color([0.1, 0.3, 0.7]) translate([fp_x + lcd_x + mod_x, fp_gap - mod_y + 1.4, fp_z + lcd_z - mod_h / 2]) cube([mod_w, 1.4, mod_h]);
    color([0.1, 0.1, 0.1]) translate([fp_x + lcd_x + mod_x + 4.8, fp_gap - mod_y + 2.8, fp_z + lcd_z + mod_h / 2 - 2.5]) cube([20.4, 11, 2.5]);
    color("silver") for (x = btn_x) translate([fp_x + x - 3, fp_gap - 3.6, fp_z + btn_z - 3]) cube([6, 3.6, 6]);
    lcd_picture();
}
module lcd_picture() translate([fp_x + lcd_x - lcd_w / 2, fp_gap - mod_y - 0.12, fp_z + lcd_z - lcd_h / 2]) {
    color([0.55, 0.11, 0.24]) translate([0, 0, lcd_h - 1.5]) cube([lcd_w, 0.1, 1.5]);
    color([1, 0.67, 0.12]) translate([0.5, 0, 2]) cube([10, 0.1, 6.5]);
    color([0.25, 0.78, 0.72]) translate([11.2, 0, 2]) cube([10, 0.1, 6.5]);
}
module stripes() for (i = [0:2]) color([[0.65, 0.13, 0.28], [0.9, 0.45, 0.12], [0.25, 0.7, 0.65]][i])
    translate([0.6, -bezel_t + 0.1, h - 10 - i * 2.4]) cube([w - 1.2, 0.5, 1.4]);

module view(e) {
    color(shell_c) base();
    color(shell_c) translate([0, 0, 1.2 * e]) cover();
    translate([0, -e, 0]) { color(black_c) bezel(); stripes(); color([0.96, 0.92, 0.82]) intersection() { labels(-bezel_t + 0.6); translate([0, -bezel_t + 0.05, 0]) cube([w, 1, h]); } }
    caps(e);
    boards();
}
module caps(e) {
    for (i = [0:4]) color(i < 2 ? (i ? [0.25, 0.7, 0.65] : [0.95, 0.62, 0.12]) : [0.9, 0.87, 0.78])
        translate([fp_x + btn_x[i], tip + grip - e * 0.5, fp_z + btn_z]) rotate([90, 0, 0]) button();
}

if (part == "assembly") view(0);
if (part == "exploded") view(45);
if (part == "clash") {              // only flat faces that touch may remain
    if (pair == 1) intersection() { base(); cover(); }
    if (pair == 2) intersection() { base(); bezel(); }
    if (pair == 3) intersection() { cover(); bezel(); }
    if (pair == 4) intersection() { base(); boards(); }
    if (pair == 5) intersection() { cover(); boards(); }
    if (pair == 6) intersection() { bezel(); union() { boards(); caps(0); } }
}
if (part == "base") base();
if (part == "cover") translate([0, d, h]) rotate([180, 0, 0]) cover();              // prints upside down
if (part == "bezel") translate([0, h, bezel_t]) rotate([90, 0, 0]) bezel(); // face down
if (part == "buttons") for (i = [0:4]) translate([i * 14, 0, 0]) button();
if (part == "coupon") intersection() {  // quick test print of the front openings
    translate([0, h, bezel_t]) rotate([90, 0, 0]) bezel();
    translate([fp_x - 2, 0, 0]) cube([w - fp_x, h, 2.6]);
}
