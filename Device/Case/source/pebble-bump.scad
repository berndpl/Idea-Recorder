// CC BY-SA 4.0; see ../README.md.
use <fit-reference.scad>
use <screwless-case.scad>
use <reinforced-rim.scad>

part = "assembly";
gap = 0;
bend = 0;
stroke = 0;
$fn = 48;
split = 5.65;
switch_y = -14.4;
select_y = -3.9;
keys = [switch_y,select_y];
crown_base = 21.68;
crown_rise = .60;
edge_round = .20;
function cap_radius(y) = y == switch_y ? 4 : 3.8;
function half_span(y) = y == switch_y ? 0 : 1.20;
locks = [[-1,-12],[-1,11],[1,11]];

module slab(a,b) { box([-30,-30,a],[30,30,b]); }

module cap_outline(y,r) {
    if (half_span(y) == 0) circle(r=r);
    else hull() for (v=[-half_span(y),half_span(y)])
        translate([0,v]) circle(r=r);
}

module key_shape(x0,x1,y,grow=0) {
    translate([x0,y,split]) rotate([0,90,0])
        linear_extrude(x1-x0) cap_outline(y,cap_radius(y)+grow);
}

module pebble_crown(y) {
    r = cap_radius(y);
    edge_center = r-edge_round;
    sagitta = crown_rise-edge_round;
    // The edge fillet is tangent to the spherical crown and the cap skirt.
    sphere_r = (edge_center*edge_center+sagitta*sagitta)/(2*sagitta)+edge_round;
    join = asin(edge_center/(sphere_r-edge_round));
    center_x = crown_base+crown_rise-sphere_r;
    hull() {
        for (i=[0:8]) {
            a = join*i/8;
            x = crown_base+edge_round*sin(a);
            key_shape(x-.01,x,y,edge_round*(cos(a)-1));
        }
        for (i=[1:16]) {
            a = join*(1-i/16);
            x = center_x+sphere_r*cos(a);
            key_shape(x-.01,x,y,max(.025,sphere_r*sin(a))-r);
        }
    }
}

module flange(x0,x1,y,clear=0) {
    intersection() {
        key_shape(x0,x1,y,.40+clear);
        slab(1.72-clear,11);
    }
}

module keycap(y,s=0) {
    translate([-s,0,0]) union() {
        difference() {
            flange(17.20,19.25,y);
            // Clear the PCB edge under travel without shortening the switch-facing heel.
            translate([0,y,0]) side_profile(
                [[16.95,6.8],[17.20,6.8],[17.39,7.13],[17.39,11],[16.95,11]],12);
        }
        key_shape(19.20,crown_base,y);
        pebble_crown(y);
    }
}

module key_clearances() {
    for (y=keys) {
        flange(16.8,19.52,y,.18);
        key_shape(19.50,23,y,.25);
    }
}

module donor() {
    difference() {
        union() {
            bezel();
            // Restore the wall behind the old openings before cutting the new ones.
            intersection() {
                front_flip() hull() reference_front();
                for (y=keys) box([18.55,y-4.8,2.55],[22,y+4.8,8.92]);
            }
        }
        key_clearances();
    }
}

module rails() {
    difference() {
        translate([0,0,split-.78]) linear_extrude(1.68)
            difference() {
                rounded_rect(37.58,48.02,4.35);
                rounded_rect(34.65,45.25,4.05);
            }
        key_clearances();
        // Preserve the LED and USB-C tunnels.
        box([-11,-27,split-.80],[6,-21.9,split+1]);
        // Free the snap beams above their supported roots.
        for (p=locks) at_side(p.x,p.y)
            box([16.9,-3.75,split-.60],[19.5,3.75,split+1]);
        // The upper half has an 18.6 mm inside wall at the straight sides.
        difference() {
            slab(split-.001,split+1);
            translate([0,0,split-.02]) linear_extrude(1.04)
                rounded_rect(36.76,47.54,4.43);
        }
    }
}

module new_tab(f=0) {
    profile = [[17.48,4.62],[18.84,4.62],[18.79,5.28],
        [18.38,5.69],[18.37,7.89],[18.83,8.26],[18.83,8.40],
        [18.33,9.15],[17.54,9.15],[17.48,8.88],[17.47,5.55]];
    side_profile([for (p=profile) [p.x-f*pow(max(0,p.y-5.05)/3.21,1.55),p.y]],6.65);
}

module recess() {
    side_profile([[18.2,8.03],[18.57,8.03],[18.95,8.26],
        [18.95,8.59],[18.60,9.13],[18.2,9.13]],7.25);
}

module rear(f=0) {
    difference() {
        union() {
            intersection() { reinforced_back(); slab(-.01,2.40001); }
            intersection() { donor(); slab(2.39999,split); }
            rails();
            // Keep the four screwless board stops; discard the old snaps.
            intersection() {
                cover();
                for (x=[-14,14],y=[-22.2,21.8])
                    translate([x,y,1.2]) cylinder(r=1.65,h=6.05);
            }
            for (p=locks) at_side(p.x,p.y) new_tab(f);
        }
        key_clearances();
        translate([0,26.14,split-.2]) scale([5.4,1.45,1.11]) sphere(1);
    }
}

module front() {
    difference() {
        intersection() { donor(); slab(split,13.06); }
        for (p=locks) at_side(p.x,p.y) recess();
    }
}

module buttons_print() {
    translate([-17.2,0,0]) for(y=keys)
        translate([17.2,y,0]) rotate([0,-90,0])
            translate([-17.2,-y,-split]) keycap(y);
}

if (part=="back") rear();
else if (part=="front") front_flip() front();
else if (part=="front-assembled") front();
else if (part=="buttons") buttons_print();
else if (part=="buttons-assembled") for(y=keys) keycap(y);
else if (part=="closure-check") intersection() { rear(bend); translate([0,0,gap]) front(); }
else if (part=="pcb-check") intersection() { pcb_witness(); union() { rear(bend); front(); } }
else if (part=="button-check") intersection() {
    for(y=keys) keycap(y,stroke);
    union() { rear(); front(); if (stroke >= 0) pcb_witness(); }
}
else if (part=="web-check") difference() {
    box([19.8,-10.13,4.9],[21.55,-9.17,6.4]);
    union() { rear(); front(); }
}
else if (part=="drop-check") intersection() {
    translate([0,0,gap]) for(y=keys) keycap(y);
    rear();
}
else if (part=="plate") {
    color("#537b82") render() rear();
    color("#d8b78f") translate([49,0,0]) render() front_flip() front();
    color("#ece6da") translate([60,-30.5,0]) render() buttons_print();
}
else {
    color("#537b82") render() rear();
    color("#d8b78f") translate([0,0,part=="opened" ? 15 : 0]) render() front();
    color("#ece6da") render() for(y=keys) keycap(y);
}
