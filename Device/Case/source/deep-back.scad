// CC BY-SA 4.0; see ../README.md.
use <screwless-case.scad>
use <corner-snap.scad>
use <speaker-bay.scad>
use <waveshare-electronics-negative.scad>

part = "assembly";
gap = 0;
stroke = 0;
display_drop = 0;
$fn = 48;
keys = [-14.4,-3.9];
base_depth = 13.66;
// Extra rear depth for the board's rear header and the stacked battery.
// Inserted just above the back's floor, so the board, display, USB-C opening
// and buttons keep their positions relative to each other.
extra = 2.60;
insert_z = 1.47;
depth = base_depth+extra;

// Battery bay beside the rear header (header spans case x -16.06..-9.74).
// Floor top z 1.40; lowest board part over the bay at z 7.84 (microSD 8.79).
// Posts at (+-14, -22.2/21.8). Alternative: 25.6 x 30.5 x 6.7 stopping at y 10.4.
battery = [25.6,40,5.7];
battery_min = [-9.3,-20.1,1.75];
battery_clear = .30;
module battery_cell(grow=0) {
    translate(battery_min-[grow,grow,grow]) cube(battery+2*[grow,grow,grow]);
}

module slab(a,b) { box([-30,-30,a],[30,30,b]); }
module raised() { translate([0,0,extra]) children(); }
module board_frame() { translate([-17,-23.9,8.04+extra]) children(); }

module deep_rear() {
    intersection() { snap_rear(); slab(-1,insert_z); }
    raised() intersection() { snap_rear(); slab(insert_z,30); }
    translate([0,0,insert_z]) linear_extrude(extra)
        projection(cut=true) translate([0,0,-insert_z]) snap_rear();
}

module deep_front() { raised() speaker_front(); }
// Cut through the board, header and battery bay at y = 5, looking along +Y.
module cut() { intersection() { children(); box([-30,4.8,-1],[30,5.2,20]); } }

module front_print() { translate([0,0,base_depth]) rotate([0,180,0]) speaker_front(); }

if (part=="back") deep_rear();
else if (part=="front") front_print();
else if (part=="front-assembled") deep_front();
else if (part=="buttons") free_buttons_print();
else if (part=="buttons-assembled") raised() for(y=keys) free_keycap(y);
else if (part=="closure-check") intersection() { deep_rear(); translate([0,0,gap]) deep_front(); }
else if (part=="pcb-check") intersection() { raised() pcb_witness(); union() { deep_rear(); deep_front(); } }
else if (part=="board-check") intersection() { board_frame() waveshare_controller(0); deep_rear(); }
else if (part=="display-check") intersection() {
    translate([0,0,-display_drop]) board_frame() waveshare_display(0); deep_front();
}
else if (part=="button-check") intersection() {
    raised() for(y=keys) free_keycap(y,stroke);
    union() { deep_rear(); deep_front(); if (stroke >= 0) raised() pcb_witness(); }
}
else if (part=="switch-check") intersection() {
    raised() for(y=keys) free_keycap(y,stroke);
    board_frame() for (i=[0:1]) waveshare_button(i,0);
}
else if (part=="battery-check") intersection() {
    battery_cell(battery_clear);
    union() { deep_rear(); board_frame() waveshare_controller(0); }
}
// Reference 35 x 35 x 5 pouch stacked under the board and header.
else if (part=="bay-rear") intersection() { battery_cell(battery_clear); deep_rear(); }
else if (part=="bay-board") intersection() { battery_cell(battery_clear); board_frame() waveshare_controller(0); }
else if (part=="stacked-check") intersection() {
    board_frame() waveshare_battery(); deep_rear();
}
else if (part=="plate") {
    color("#537b82") render() deep_rear();
    color("#d8b78f") translate([49,0,0]) render() front_print();
    color("#ece6da") translate([60,-30.5,0]) render() free_buttons_print();
}
else if (part=="section") {
    color("#537b82") cut() deep_rear();
    color("#d8b78f") cut() deep_front();
    color("#2f6f4e") cut() board_frame() waveshare_controller(0);
    color("#c9a24f") cut() battery_cell();
}
else {
    color("#537b82") render() deep_rear();
    color("#d8b78f") translate([0,0,part=="opened" ? 15 : 0]) render() deep_front();
    color("#ece6da") render() raised() for(y=keys) free_keycap(y);
}
