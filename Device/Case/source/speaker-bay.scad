// CC BY-SA 4.0; see ../README.md.
use <screwless-case.scad>
use <corner-snap.scad>
use <waveshare-electronics-negative.scad>

part = "assembly";
gap = 0;
stroke = 0;
display_drop = 0;
$fn = 48;
keys = [-14.4,-3.9];
depth = 13.66;
// Speaker bay between the two guide walls at the +Y end of the front.
speaker_gap = 15.2;
old_wall = [4.4,5.6];
wall_t = 1.2;
wall_y = [18.3,24.2];
wall_z = [8.9,12.5];

module speaker_front() {
    difference() {
        located_front();
        for (s=[-1,1]) scale([s,1,1])
            box([old_wall[0]-.05,wall_y[0]-.05,wall_z[0]-.05],[old_wall[1]+.05,24.0,12.44]);
    }
    for (s=[-1,1]) scale([s,1,1])
        box([speaker_gap/2,wall_y[0],wall_z[0]],[speaker_gap/2+wall_t,wall_y[1],wall_z[1]]);
}

module print_front() { translate([0,0,depth]) rotate([0,180,0]) speaker_front(); }

if (part=="back") snap_rear();
else if (part=="front") print_front();
else if (part=="front-assembled") speaker_front();
else if (part=="buttons") free_buttons_print();
else if (part=="buttons-assembled") for(y=keys) free_keycap(y);
else if (part=="closure-check") intersection() { snap_rear(); translate([0,0,gap]) speaker_front(); }
else if (part=="pcb-check") intersection() { pcb_witness(); union() { snap_rear(); speaker_front(); } }
else if (part=="display-check") intersection() {
    translate([0,0,-display_drop]) waveshare_frame() waveshare_display(0); speaker_front();
}
else if (part=="controller-check") intersection() {
    waveshare_frame() waveshare_controller(0); speaker_front();
}
else if (part=="button-check") intersection() {
    for(y=keys) free_keycap(y,stroke);
    union() { snap_rear(); speaker_front(); if (stroke >= 0) pcb_witness(); }
}
else if (part=="bay") {
    // Inside of the front at the speaker end, viewed from the board side.
    color("#d8b78f") render() intersection() { print_front(); box([-20,15,0],[20,27,8]); }
}
else if (part=="plate") {
    color("#537b82") render() snap_rear();
    color("#d8b78f") translate([49,0,0]) render() print_front();
    color("#ece6da") translate([60,-30.5,0]) render() free_buttons_print();
}
else {
    color("#537b82") render() snap_rear();
    color("#d8b78f") translate([0,0,part=="opened" ? 15 : 0]) render() speaker_front();
    color("#ece6da") render() for(y=keys) free_keycap(y);
}
