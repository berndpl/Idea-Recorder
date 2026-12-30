// CC BY-SA 4.0; see ../README.md.
include <pebble-bump.scad>

crown_rise = 1.60;
edge_round = .30;
function cap_radius(y) = y == switch_y ? 3.2 : 3;
function half_span(y) = y == switch_y ? 0 : 1;

// Keep the same captive flange and switch-contact surface under the smaller face.
module flange(x0,x1,y,clear=0) {
    radius = (y == switch_y ? 4 : 3.8)+.40+clear;
    span = y == switch_y ? 0 : 1.20;
    intersection() {
        translate([x0,y,split]) rotate([0,90,0])
            linear_extrude(x1-x0) hull()
                for (v=[-span,span]) translate([0,v]) circle(r=radius);
        slab(1.72-clear,11);
    }
}
