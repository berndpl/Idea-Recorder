// CC BY-SA 4.0; see ../README.md.
// Wraps free-travel parts so they can sit beside the corner-snap modules
// of the same name. The region matches corner-snap's 15 x 10 mm USB cut.
use <compact-dome.scad>
use <free-travel.scad>

module usb_region() {
    translate([.03,-24.0,8.07]) rotate([90,0,0])
        linear_extrude(8) offset(r=2) square([11,6],center=true);
}

module ft_rear_fill() { intersection() { rear(); usb_region(); } }
module ft_front_fill() { intersection() { located_front(); usb_region(); } }
module ft_keycap(y,s=0) { free_keycap(y,s); }
module ft_buttons_print() { free_buttons_print(); }
