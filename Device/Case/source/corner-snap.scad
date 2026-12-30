// CC BY-SA 4.0; see ../README.md.
use <screwless-case.scad>
use <reinforced-rim.scad>
use <compact-dome.scad>
use <waveshare-electronics-negative.scad>

part = "assembly";
gap = 0;
stroke = 0;
display_drop = 0;
$fn = 48;
split = 5.65;
keys = [-14.4,-3.9];
base_depth = 13.06;
// Raise the bezel so the 4.3 mm touch-display stack meets it with light preload.
lift = .60;
lift_z = 10.40;
depth = base_depth+lift;
// Snug board so a press reaches the switch instead of shifting the board.
board_clear = .10;
display_clear = .30;
seat_z = 8.31;
// Away from snaps, switches, microSD and edge parts on the board's top side.
// Waveshare side switches end 0.55 mm past the PCB edge; leave a small heel gap.
switch_tip = 17.55;
heel_gap = .15;
heel = switch_tip+heel_gap;
// Corner snaps replace the three tongues: a bead on the rear rail's four
// corners clicks into a groove in the front wall, below the board (z 7.24).
snap_lo = 6.20;
snap_peak = 6.60;
snap_hi = 7.00;
snap_bite = .20;
snap_clear = .12;
groove_depth = snap_bite+.10;
// Opening for the magnetic USB-C tip, centered on the receptacle.
usb_center = [.03,8.07];
usb_size = [15,10];
usb_r = 2;
ribs = [[-1,-19.5],[-1,2.5],[-1,18],[1,-21.5],[1,20]];

module slab(a,b) { box([-30,-30,a],[30,30,b]); }
module waveshare_frame() { translate([-17,-23.9,8.04]) children(); }

// The front without the old tongue recesses.
module base_front() { intersection() { donor(); slab(split,base_depth); } }

module lifted_front() {
    intersection() { base_front(); slab(split,lift_z); }
    translate([0,0,lift]) intersection() { base_front(); slab(lift_z,base_depth); }
    translate([0,0,lift_z]) linear_extrude(lift)
        projection(cut=true) translate([0,0,-lift_z]) base_front();
}

module front_ring(z) { projection(cut=true) translate([0,0,-z]) base_front(); }
module front_inner() { difference() { hull() front_ring(6.4); front_ring(6.4); } }

module corner_zone() {
    for (sx=[-1,1],sy=[-1,1]) scale([sx,sy]) translate([11.5,19.6]) square([20,12]);
}

module corner_band(outer,inner=-1.6) {
    intersection() {
        corner_zone();
        difference() { offset(delta=outer) front_inner(); offset(delta=inner) front_inner(); }
    }
}

function bead_off(z) = z <= snap_peak
    ? -snap_clear+(snap_bite+snap_clear)*(z-snap_lo)/(snap_peak-snap_lo)
    : snap_bite-(snap_bite+snap_clear)*(z-snap_peak)/(snap_hi-snap_peak);

module corner_snaps() {
    // Below the seam the corner fill fuses into the rear wall.
    translate([0,0,split-.78]) linear_extrude(.78) corner_band(.10);
    translate([0,0,split]) linear_extrude(snap_lo-split) corner_band(-snap_clear);
    steps = 16;
    for (i=[0:steps-1]) let(z0=snap_lo+(snap_hi-snap_lo)*i/steps,
                            z1=snap_lo+(snap_hi-snap_lo)*(i+1)/steps)
        translate([0,0,z0]) linear_extrude(z1-z0+.001)
            corner_band(min(bead_off(z0),bead_off(z1)));
}

module corner_grooves() {
    translate([0,0,snap_lo-.10]) linear_extrude(snap_hi-snap_lo+.15)
        corner_band(groove_depth,-.5);
}

module usb_cut() {
    translate([usb_center.x,-24.0,usb_center.y]) rotate([90,0,0])
        linear_extrude(8) offset(r=usb_r) square(usb_size-2*[usb_r,usb_r],center=true);
}

module plain_rails() {
    difference() {
        translate([0,0,split-.78]) linear_extrude(1.68)
            difference() {
                rounded_rect(37.58,48.02,4.35);
                rounded_rect(34.65,45.25,4.05);
            }
        key_clearances();
        box([-11,-27,split-.80],[6,-21.9,split+1]);
        difference() {
            slab(split-.001,split+1);
            translate([0,0,split-.02]) linear_extrude(1.04)
                rounded_rect(36.76,47.54,4.43);
        }
    }
}

module snap_rear() {
    difference() {
        union() {
            intersection() { reinforced_back(); slab(-.01,2.40001); }
            intersection() { donor(); slab(2.39999,split); }
            plain_rails();
            intersection() {
                cover();
                for (x=[-14,14],y=[-22.2,21.8])
                    translate([x,y,1.2]) cylinder(r=1.65,h=6.05);
            }
            corner_snaps();
        }
        key_clearances();
        translate([0,26.14,split-.2]) scale([5.4,1.45,1.11]) sphere(1);
        usb_cut();
    }
}

module locating_rib() {
    board = 17+board_clear;
    glass = 15.9+display_clear;
    // Starts above the corner snaps; a short lead-in still guides the board.
    side_profile([[19.4,7.10],[board+.15,7.10],[board,7.25],[board,seat_z],
        [glass,seat_z],[glass,11.85+lift+.15],[19.4,11.85+lift+.15]],2.4);
}

module located_front() {
    difference() {
        union() {
            lifted_front();
            intersection() {
                hull() lifted_front();
                for (r=ribs) at_side(r.x,r.y) locating_rib();
            }
        }
        corner_grooves();
        usb_cut();
    }
}

module free_keycap(y,s=0) {
    difference() {
        keycap(y,s);
        translate([-s,0,0]) box([-30,-30,-30],[heel,30,30]);
    }
}

module free_buttons_print() {
    translate([-heel,0,0]) for(y=keys)
        translate([heel,y,0]) rotate([0,-90,0])
            translate([-heel,-y,-split]) free_keycap(y);
}

module switches() { waveshare_frame() for (i=[0:1]) waveshare_button(i,0); }

// Section at the Switch key showing the heel gap to the switch actuator.
module cut() { intersection() { children(); box([8,-14.4,0],[26,30,16]); } }

// Diagonal cut through the +X+Y corner snap.
module diag() { intersection() { children(); translate([14,19.4,0]) rotate([0,0,45]) box([1.5,-.2,3.5],[8,.2,9.5]); } }

module print_front() { translate([0,0,depth]) rotate([0,180,0]) located_front(); }

if (part=="back") snap_rear();
else if (part=="front") print_front();
else if (part=="front-assembled") located_front();
else if (part=="buttons") free_buttons_print();
else if (part=="buttons-assembled") for(y=keys) free_keycap(y);
else if (part=="closure-check") intersection() { snap_rear(); translate([0,0,gap]) located_front(); }
else if (part=="pcb-check") intersection() { pcb_witness(); union() { snap_rear(); located_front(); } }
else if (part=="controller-check") intersection() {
    waveshare_frame() waveshare_controller(0); located_front();
}
else if (part=="display-check") intersection() {
    translate([0,0,-display_drop]) waveshare_frame() waveshare_display(0); located_front();
}
else if (part=="button-check") intersection() {
    for(y=keys) free_keycap(y,stroke);
    union() { snap_rear(); located_front(); if (stroke >= 0) pcb_witness(); }
}
else if (part=="switch-check") intersection() { for(y=keys) free_keycap(y,stroke); switches(); }
else if (part=="travel") {
    color("#537b82") cut() snap_rear();
    color("#d8b78f") cut() located_front();
    color("#ece6da") cut() for(y=keys) free_keycap(y);
    color("#2f6f4e") cut() waveshare_frame() waveshare_controller(0);
    color("#c4572f") cut() switches();
}
else if (part=="snap-check") intersection() { snap_rear(); translate([0,0,gap]) located_front(); }
else if (part=="usb-check") intersection() {
    waveshare_frame() waveshare_controller(0); union() { snap_rear(); located_front(); }
}
else if (part=="bead-board-check") intersection() {
    waveshare_frame() waveshare_controller(0); corner_snaps();
}
else if (part=="snap-section") {
    color("#537b82") diag() snap_rear();
    color("#d8b78f") diag() located_front();
}
else if (part=="usb-view") {
    color("#537b82") render() snap_rear();
    color("#d8b78f") render() located_front();
    color("#ece6da") render() for(y=keys) free_keycap(y);
}
else if (part=="plate") {
    color("#537b82") render() snap_rear();
    color("#d8b78f") translate([49,0,0]) render() print_front();
    color("#ece6da") translate([60,-30.5,0]) render() free_buttons_print();
}
else if (part=="inside") {
    color("#537b82") render() snap_rear();
    color("#2f6f4e") waveshare_frame() waveshare_controller(0);
    color("#d8b78f") translate([46,0,0]) render() print_front();
    for (r=ribs) color("#c4572f") translate([46,0,0]) translate([0,0,depth]) rotate([0,180,0])
        intersection() { hull() lifted_front(); at_side(r.x,r.y) locating_rib(); }
}
else {
    color("#537b82") render() snap_rear();
    color("#d8b78f") translate([0,0,part=="opened" ? 15 : 0]) render() located_front();
    color("#ece6da") render() for(y=keys) free_keycap(y);
    if (part=="fit") color("#2f6f4e") waveshare_frame() { waveshare_controller(0); waveshare_display(0); }
}
