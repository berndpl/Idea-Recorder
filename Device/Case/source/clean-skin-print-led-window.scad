// Strap-swell clean skin with the LED hole closed by a thin light window.
// The outer 0.6 mm of the 2.9 mm end wall stays solid, so the case is closed
// and flush outside; behind it a 2.8 mm wide, 2.3 mm deep pocket (teardrop
// roof, no support) brings the board LED up to the skin so its light shows
// through the PLA.
include <clean-skin-print-strap-swell.scad>

led_window = 0.6;   // skin left at the outer face; about 1.5 extrusion lines

module led_hole() {
    translate([led_c[0], -25.9+led_window, led_c[1]]) rotate([-90,0,0])
        linear_extrude(25.9-23-led_window+.5)
            hull() { circle(d=led_d,$fn=40); translate([0,led_d/2*sqrt(2)]) square(.01,center=true); }
}
