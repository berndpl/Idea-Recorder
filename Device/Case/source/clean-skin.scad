// CC BY-SA 4.0; see ../README.md.
// deep-back with the original USB-C opening restored and a clean outer skin:
// one rounded body with equal top and bottom edge rounds replaces the
// stacked, banded outer surface of the earlier revisions.
use <screwless-case.scad>
use <deep-back.scad>
use <usb-fill.scad>
use <envelope.scad>
use <big-keys.scad>
use <corner-snap.scad>
use <waveshare-electronics-negative.scad>

part = "assembly";
gap = 0;
stroke = 0;
display_drop = 0;
$fn = 48;
keys = [-14.4,-3.9];
extra = 2.60;
depth = 13.66+extra;
battery = [25.6,40,5.7];
battery_min = [-9.3,-20.1,1.75];
battery_clear = .30;

module raised() { translate([0,0,extra]) children(); }
module board_frame() { translate([-17,-23.9,8.04+extra]) children(); }
module battery_cell(grow=0) {
    translate(battery_min-[grow,grow,grow]) cube(battery+2*[grow,grow,grow]);
}

// Fill the magnetic-tip opening back with the free-travel walls.
module usb_rear() { union() { deep_rear(); raised() ft_rear_fill(); } }
module usb_front() { union() { deep_front(); raised() ft_front_fill(); } }
seam = 8.25;
rear_skin = 1.2;
front_skin = 1.0;
// Perimeter skin only: the edge rounds and side walls, never the flat
// faces inside them, so the display window and floor stay untouched.
module skin(t) {
    difference() {
        envelope(0);
        envelope(t);
        translate([0,0,-1]) linear_extrude(30)
            offset(r=plan_core_r) square([43.4-2*(2.4+.5)-2*plan_core_r,51.8-2*(2.4+.5)-2*plan_core_r],center=true);
    }
}
plan_core_r = 9-(2.4+.5);

// Real openings that the skin fill must leave open.
module keep() {
    box([-10.7,-27,9.6],[-7.9,-23,12.4]);   // LED / mic
    box([-5.6,-27,7.3],[5.6,-23,12.5]);     // USB-C
}

// Solid wall behind the keys: refill the mesh-derived slivers and stubs, then
// the key pockets and openings are recut cleanly. The recut pockets also
// clear the switch bodies; the front fill stays outside their tips (x 17.55).
module key_fill_rear() { box([16.9,-20,4.0],[19.6,2.0,seam]); }
module key_fill_front() { box([17.7,-18.7,seam],[19.6,1.4,13.6]); }
module key_rail_trim() { box([16.9,-18.7,seam],[18.7,1.4,9.6]); }

// Strap-charm eyelet at the -X/+Y bottom edge: a side slot and a floor slot
// joined by a curved 5 x 3 mm channel through a small inside boss.
eye_y = 12.5;
eye_w = 5.0;
eye_t = 3.0;
eye_z = 4.1;
eye_x = -19.8;
eye_bend = 1.8;
// Stays under the board's underside parts (x > -17, z > 5.14).
module eyelet_boss() {
    box([-22,eye_y-eye_w/2-1.6,-1],[-17.15,eye_y+eye_w/2+1.6,7]);
    box([-22,eye_y-eye_w/2-1.6,-1],[-15.4,eye_y+eye_w/2+1.6,4.9]);
}
// Stadium section: eye_t across the strap, eye_w along its width (2D y).
module eye_section() {
    hull() for (v=[-1,1]) translate([0,v*(eye_w-eye_t)/2]) circle(d=eye_t,$fn=32);
}
module eyelet_tunnel() {
    translate([0,eye_y,0]) {
        translate([-24,0,eye_z]) rotate([0,90,0]) linear_extrude(24+eye_x) eye_section();
        translate([eye_x,0,eye_z-eye_bend]) rotate([90,0,0])
            rotate_extrude(angle=90,$fn=48) translate([eye_bend,0]) eye_section();
        translate([eye_x+eye_bend,0,-1]) linear_extrude(eye_z-eye_bend+1) eye_section();
    }
}

// The +Y end wall is 1.9 mm (y 24.0-25.9); refill it to the envelope so the
// stacked mesh dishes, step and insert slit give way to a plain wall.
pry_wall = 1.9;
module pry_fill() { intersection() { skin(pry_wall); box([-6,23,-1],[6,27.5,seam]); } }

module clean_rear() {
    difference() {
        intersection() {
            envelope(0);
            union() {
                usb_rear();
                difference() { intersection() { skin(rear_skin); slab(-1,seam); } keep(); }
                pry_fill();
                eyelet_boss();
                key_fill_rear();
            }
        }
        key_rail_trim();
        eyelet_tunnel();
        sd_space();
        sd_notch();
        raised() { big_openings(keys); big_pockets(keys); }
    }
}

// Three mic-direction holes in the +Y bezel band, through the 1.2 mm bezel.
mic_y = 20.3;
mic_pitch = 3.4;
mic_d = 1.8;
module mic_holes() {
    for (i=[-1:1]) translate([i*mic_pitch,mic_y,14]) cylinder(d=mic_d,h=3,$fn=24);
}

// microSD card in the board's underside socket (board frame x 18.81-33.83,
// y 24.60-40.72, z -1.85..0.61), entering from the +X board edge. A latched
// card is assumed to stand 2 mm proud of the board edge; carve the rail and
// the front's inner wall so it has room, and so it can eject with the
// front removed (it clears the rear wall above the seam).
sd_y = 8.76;
sd_w = 11;
sd_proud = 2.0;
sd_z = [8.79,11.25];
module sd_card() {
    translate([17+sd_proud-15,sd_y-sd_w/2,(sd_z[0]+sd_z[1])/2-.35]) cube([15,sd_w,.7]);
}
// Rounded U-pocket carved into the inside of the rear wall under the card for
// clearance around it; the outer 1.7 mm of the wall stays closed.
sd_notch_bottom = 6.25;
sd_notch_r = 1.5;
sd_notch_reach = 20.0;
module sd_notch() {
    hull() for (y=[sd_y-sd_w/2-.5+sd_notch_r,sd_y+sd_w/2+.5-sd_notch_r]) {
        translate([16.9,y,sd_notch_bottom+sd_notch_r]) rotate([0,90,0]) cylinder(r=sd_notch_r,h=sd_notch_reach-16.9,$fn=40);
        translate([16.9,y-sd_notch_r,seam]) cube([sd_notch_reach-16.9,2*sd_notch_r,.5]);
    }
}
module sd_space() { box([17.0,sd_y-sd_w/2-.5,8.5],[17+sd_proud+.6,sd_y+sd_w/2+.5,sd_z[1]+.3]); }

// Display window, rebuilt so every corner is concentric with the firmware's
// corner icon: 200 px over the 27.6 mm active area (0.138 mm/px), ring
// centre at pixel (13,14) from each corner, i.e. about 1.93 mm inset.
aa = 27.6;
aa_y = 2.3;
icon_inset = 1.93;
bezel_under = 15.05;
module window_outline(o) {
    translate([0,aa_y]) offset(r=icon_inset+o,$fn=64) square(aa-2*icon_inset,center=true);
}
module window_fill() {
    translate([0,aa_y,bezel_under]) linear_extrude(1.3) square([31.2,31.2],center=true);
}
module window_cut() {
    translate([0,0,15.0]) linear_extrude(.45) window_outline(.2);
    hull() {
        translate([0,0,15.44]) linear_extrude(.01) window_outline(.2);
        translate([0,0,16.30]) linear_extrude(.01) window_outline(1.05);
    }
}

module clean_front() {
    difference() {
        intersection() {
            envelope(0);
            union() {
                usb_front();
                difference() { intersection() { skin(front_skin); slab(seam,30); } keep(); }
                window_fill();
                key_fill_front();
            }
        }
        window_cut();
        sd_space();
        raised() corner_grooves();
        raised() { big_openings(keys); big_pockets(keys); }
        mic_holes();
    }
}

module front_print() { translate([0,0,depth]) rotate([0,180,0]) clean_front(); }
module slab(a,b) { box([-30,-30,a],[30,30,b]); }
module cut() { intersection() { children(); box([-12,-27,-1],[12,-20,20]); } }

if (part=="back") clean_rear();
else if (part=="front") front_print();
else if (part=="front-assembled") clean_front();
else if (part=="buttons") big_buttons_print(keys);
else if (part=="buttons-assembled") raised() for(y=keys) big_keycap(y);
else if (part=="closure-check") intersection() { clean_rear(); translate([0,0,gap]) clean_front(); }
else if (part=="pcb-check") intersection() { raised() pcb_witness(); union() { clean_rear(); clean_front(); } }
else if (part=="board-check") intersection() { board_frame() waveshare_controller(0); clean_rear(); }
else if (part=="display-check") intersection() {
    translate([0,0,-display_drop]) board_frame() waveshare_display(0); clean_front();
}
else if (part=="battery-check") intersection() {
    battery_cell(battery_clear); union() { clean_rear(); board_frame() waveshare_controller(0); }
}
else if (part=="button-check") intersection() {
    raised() for(y=keys) big_keycap(y,stroke);
    union() { clean_rear(); clean_front(); if (stroke >= 0) raised() pcb_witness(); }
}
else if (part=="sd-check") intersection() {
    minkowski() { sd_card(); cube(.6,center=true); }
    union() { clean_rear(); clean_front(); }
}
else if (part=="internals-board") board_frame() waveshare_controller(0);
else if (part=="internals-display") board_frame() waveshare_display(0);
else if (part=="internals-battery") battery_cell(0);
else if (part=="internals-sd") sd_card();
else if (part=="usb-view") {
    color("#537b82") render() cut() clean_rear();
    color("#d8b78f") render() cut() clean_front();
}
else if (part=="plate") {
    color("#537b82") render() clean_rear();
    color("#d8b78f") translate([49,0,0]) render() front_print();
    color("#ece6da") translate([60,-30.5,0]) render() big_buttons_print(keys);
}
else if (part!="none") {
    color("#537b82") render() clean_rear();
    color("#d8b78f") translate([0,0,part=="opened" ? 15 : 0]) render() clean_front();
    color("#ece6da") render() raised() for(y=keys) big_keycap(y);
}
