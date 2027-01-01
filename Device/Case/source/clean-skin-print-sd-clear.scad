// Firm-fit clean skin with more room for the SD card. The card sticks 2 mm
// out of the board edge into the +X wall; in print it still touched the case.
// The SD pocket in both halves is wider (1.2 mm more along the wall), deeper
// (0.7 mm further into the wall) and 0.4 mm taller, and it stays open down to
// the seam so the front slides past the card while closing. The firm rail is
// notched by the same wider pocket, so it no longer ends right at the card.
include <clean-skin-print-firm-fit.scad>

sd_clear_lo = 0.7;    // pocket edge past the card towards the keys (was 0.5)
sd_clear_hi = 1.5;    // pocket edge past the card towards the corner (was 0.5)
sd_reach = 20.3;      // pocket depth into the wall (was 19.6); 1.4 mm outer wall
sd_top = 11.95;       // pocket top (was 11.55)
sd_y0 = sd_y - sd_w/2 - sd_clear_lo;
sd_y1 = sd_y + sd_w/2 + sd_clear_hi;

module sd_space() { box([17.0, sd_y0, 8.5], [sd_reach, sd_y1, sd_top]); }
module sd_lip_cut() { box([17.0, sd_y0, seam-.01], [sd_reach, sd_y1, 8.6]); }
module sd_notch() {
    hull() for (y=[sd_y0+sd_notch_r, sd_y1-sd_notch_r]) {
        translate([16.9,y,sd_notch_bottom+sd_notch_r]) rotate([0,90,0]) cylinder(r=sd_notch_r,h=sd_reach-16.9,$fn=40);
        translate([16.9,y-sd_notch_r,seam]) cube([sd_reach-16.9,2*sd_notch_r,.5]);
    }
}

// Build order: front-assembled, then rail (clean-skin-print-sd-clear-rail.scad), then back.
module front_closed() { import("clean-skin-print-sd-clear-front-assembled.stl", convexity=10); }
module print_rear() {
    difference() {
        union() {
            support_free(depth-seam+2) {
                union() { render() clean_rear(); import("clean-skin-print-sd-clear-rail.off", convexity=10); }
                render() rear_zone();
                envelope(0);
            }
            render() swell();
        }
        strap_slot();
    }
}
