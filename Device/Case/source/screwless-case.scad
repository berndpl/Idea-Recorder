// CC BY-SA 4.0. Third-party source and changes: see ../README.md.
use <fit-reference.scad>

part = "assembly";
gap = 0;
flex = 0;
button_base = 17.57;
button_z = 5.65;
button_travel = 0;
$fn = 56;

depth = 13.05;
seam = 2.4;
sites = [[-1,-15.60],[-1,-4.10],[1,9.90]];
button_sites = [-15.60,-4.10];
pad_x = [-14,14];
pad_y = [-22.20,21.80];
tab_width = 6.30;
tab_root = 2.50;
tab_peak = 7.19;
snap_bite = 0.25;

module box(lo,hi) { translate(lo) cube(hi-lo); }
module front_flip() { translate([0,0,depth]) rotate([0,180,0]) children(); }

module at_side(side,y) {
    translate([0,y,0]) scale([side,1,1]) children();
}

module side_profile(points,w) {
    translate([0,w/2,0]) rotate([90,0,0])
        linear_extrude(w) polygon(points);
}

function flex_shape(z) = let(t=max(0,(z-tab_root)/(tab_peak-tab_root)))
    t<=1 ? t*t*(3-t)/2 : 1+1.5*(t-1);

module snap(bend=0) {
    profile = [
        [17.25,2.30],[18.58,2.30],[18.55,2.77],[18.43,3.36],
        [18.42,6.78],[18.43,7.01],[18.60+snap_bite,tab_peak],
        [18.60+snap_bite,7.30],[18.36,8.08],[17.52,8.08],
        [17.50,7.77],[17.52,6.74],[17.52,3.84],[17.46,3.40],
        [17.31,2.99],[17.25,2.66]
    ];
    side_profile([for (p=profile) [p.x-bend*flex_shape(p.y),p.y]],tab_width);
}

module snap_pocket() {
    side_profile([
        [18.36,6.99],[18.59,6.99],[18.93,7.16],[18.93,7.58],
        [18.60,8.10],[18.36,8.10]
    ],tab_width+0.50);
}

module thumb_relief() {
    translate([0,26.14,seam-0.18]) scale([5.4,1.45,1.11]) sphere(1);
}

module cover(bend=0) {
    difference() {
        union() {
            difference() {
                reference_back();
                for (p=sites) at_side(p.x,p.y)
                    box([16.98,-3.53,2.78],[19.15,3.53,8.2]);
                for (y=button_sites) at_side(1,y)
                    box([16.98,-3.53,2.78],[19.15,3.53,8.2]);
                box([16.95,-11.46,2.78],[18.74,-10.77,5.1]);
            }
            for (p=sites) at_side(p.x,p.y) snap(bend);
            // These solid stops register the PCB at its original mounting sites.
            for (x=pad_x,y=pad_y) translate([x,y,1.24])
                cylinder(r1=1.60,r2=1.48,h=5.94);
        }
        thumb_relief();
    }
}

module bezel() {
    difference() {
        union() {
            front_flip() {
                reference_front();
                for (x=pad_x,y=pad_y) translate([x,y,1.10])
                    cylinder(r=1.27,h=3.64);
            }
            for (p=sites) at_side(p.x,p.y)
                box([18.60,-3.57,6.38],[19.26,3.57,8.14]);
        }
        for (p=sites) at_side(p.x,p.y) snap_pocket();
    }
}

module buttons() {
    translate([button_base-button_travel,0,button_z])
        multmatrix([[0,0,1,0],[0,1,0,0],[-1,0,0,0],[0,0,0,1]])
            import("screwless-buttons.stl",convexity=8);
}

module shown(g=0) {
    color("#537b82") render(convexity=12) cover();
    translate([0,0,g]) {
        color("#d8b78f") render(convexity=12) bezel();
        color("#ece6da") buttons();
    }
}

module pcb_witness() {
    translate([0,0,7.24]) linear_extrude(1)
        hull() for (x=[-15.5,15.5],y=[-22.4,22.4])
            translate([x,y]) circle(r=1.5);
}

if (part=="back") cover();
else if (part=="front") front_flip() bezel();
else if (part=="front-assembled") bezel();
else if (part=="buttons-assembled") buttons();
else if (part=="plate") {
    color("#537b82") render(convexity=12) cover();
    color("#d8b78f") translate([49,0,0]) render(convexity=12) front_flip() bezel();
    color("#ece6da") translate([60,-30.5,0]) import("screwless-buttons.stl",convexity=8);
}
else if (part=="closure-check") intersection() {
    cover(flex);
    translate([0,0,gap]) bezel();
}
else if (part=="button-check") intersection() {
    buttons();
    union() { bezel(); cover(); }
}
else if (part=="pcb-check") intersection() {
    pcb_witness();
    union() { bezel(); cover(flex); }
}
else if (part=="bore-check") difference() {
    for (x=pad_x,y=pad_y) translate([x,y,8.312])
        cylinder(r=1.21,h=3.51);
    bezel();
}
else shown(part=="opened" ? 15 : 0);
