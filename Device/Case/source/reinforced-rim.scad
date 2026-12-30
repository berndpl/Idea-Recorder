// CC BY-SA 4.0. Third-party source and changes: see ../README.md.
use <screwless-case.scad>

part = "assembly";
gap = 0;
bend = 0;
travel = 0;
$fn = 56;

module rounded_rect(w, l, r) {
    hull() for (x=[-w/2+r,w/2-r],y=[-l/2+r,l/2-r])
        translate([x,y]) circle(r);
}

module rim_section(z) {
    translate([0,0,z]) linear_extrude(0.02)
        rounded_rect(36.86,47.70,4.0);
}

module reinforcing_rim() {
    difference() {
        hull() { rim_section(2.22); rim_section(4.26); }
        hull() {
            translate([0,0,2.17]) linear_extrude(0.02)
                rounded_rect(33.76,44.65,3.2);
            translate([0,0,4.3]) linear_extrude(0.02)
                rounded_rect(34.68,45.43,3.2);
        }
        // Leave the lower rail intact under the moving keycaps.
        for (y=[-14.4,-3.9])
            translate([16.7,y-3.75,2.70]) cube([3.2,7.5,2]);
    }
}

module reinforced_back(flex=0) {
    union() {
        cover(flex);
        reinforcing_rim();
    }
}

module keycaps(stroke=0) {
    translate([-stroke,0,0]) buttons();
}

module print_front() { front_flip() bezel(); }

if (part=="back") reinforced_back();
else if (part=="front") print_front();
else if (part=="front-assembled") bezel();
else if (part=="buttons-assembled") keycaps();
else if (part=="closure-check") intersection() {
    reinforced_back(bend);
    translate([0,0,gap]) bezel();
}
else if (part=="button-check") intersection() {
    keycaps(travel);
    reinforced_back();
}
else if (part=="pcb-check") intersection() {
    pcb_witness();
    reinforced_back(bend);
}
else if (part=="plate") {
    color("#537b82") render(convexity=12) reinforced_back();
    color("#d8b78f") translate([49,0,0]) render(convexity=12) print_front();
    color("#ece6da") translate([60,-30.5,0]) import("screwless-buttons.stl",convexity=8);
}
else {
    color("#537b82") render(convexity=12) reinforced_back();
    translate([0,0,part=="opened" ? 15 : 0]) {
        color("#d8b78f") render(convexity=12) bezel();
        color("#ece6da") keycaps();
    }
}
