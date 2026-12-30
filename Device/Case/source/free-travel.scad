// CC BY-SA 4.0; see ../README.md.
use <screwless-case.scad>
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
ribs = [[-1,-19.5],[-1,2.5],[-1,18],[1,-21.5],[1,20]];

module slab(a,b) { box([-30,-30,a],[30,30,b]); }
module waveshare_frame() { translate([-17,-23.9,8.04]) children(); }

module lifted_front() {
    intersection() { front(); slab(split,lift_z); }
    translate([0,0,lift]) intersection() { front(); slab(lift_z,base_depth); }
    translate([0,0,lift_z]) linear_extrude(lift)
        projection(cut=true) translate([0,0,-lift_z]) front();
}

module locating_rib() {
    board = 17+board_clear;
    glass = 15.9+display_clear;
    side_profile([[19.4,6.75],[board+.45,6.75],[board,7.20],[board,seat_z],
        [glass,seat_z],[glass,11.85+lift+.15],[19.4,11.85+lift+.15]],2.4);
}

module located_front() {
    lifted_front();
    intersection() {
        hull() lifted_front();
        for (r=ribs) at_side(r.x,r.y) locating_rib();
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

module print_front() { translate([0,0,depth]) rotate([0,180,0]) located_front(); }

if (part=="back") rear();
else if (part=="front") print_front();
else if (part=="front-assembled") located_front();
else if (part=="buttons") free_buttons_print();
else if (part=="buttons-assembled") for(y=keys) free_keycap(y);
else if (part=="closure-check") intersection() { rear(); translate([0,0,gap]) located_front(); }
else if (part=="pcb-check") intersection() { pcb_witness(); union() { rear(); located_front(); } }
else if (part=="controller-check") intersection() {
    waveshare_frame() waveshare_controller(0); located_front();
}
else if (part=="display-check") intersection() {
    translate([0,0,-display_drop]) waveshare_frame() waveshare_display(0); located_front();
}
else if (part=="button-check") intersection() {
    for(y=keys) free_keycap(y,stroke);
    union() { rear(); located_front(); if (stroke >= 0) pcb_witness(); }
}
else if (part=="switch-check") intersection() { for(y=keys) free_keycap(y,stroke); switches(); }
else if (part=="travel") {
    color("#537b82") cut() rear();
    color("#d8b78f") cut() located_front();
    color("#ece6da") cut() for(y=keys) free_keycap(y);
    color("#2f6f4e") cut() waveshare_frame() waveshare_controller(0);
    color("#c4572f") cut() switches();
}
else if (part=="plate") {
    color("#537b82") render() rear();
    color("#d8b78f") translate([49,0,0]) render() print_front();
    color("#ece6da") translate([60,-30.5,0]) render() free_buttons_print();
}
else if (part=="inside") {
    color("#537b82") render() rear();
    color("#2f6f4e") waveshare_frame() waveshare_controller(0);
    color("#d8b78f") translate([46,0,0]) render() print_front();
    for (r=ribs) color("#c4572f") translate([46,0,0]) translate([0,0,depth]) rotate([0,180,0])
        intersection() { hull() lifted_front(); at_side(r.x,r.y) locating_rib(); }
}
else {
    color("#537b82") render() rear();
    color("#d8b78f") translate([0,0,part=="opened" ? 15 : 0]) render() located_front();
    color("#ece6da") render() for(y=keys) free_keycap(y);
    if (part=="fit") color("#2f6f4e") waveshare_frame() { waveshare_controller(0); waveshare_display(0); }
}
