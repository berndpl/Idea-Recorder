// LED-window clean skin with a firmer closure; the outside is unchanged.
// - The rear rail rises 2.15 mm into the front instead of 0.9 mm and follows
//   the front's real inner wall with 0.10 mm clearance (was 0.22-0.28 mm).
//   Each 0.2 mm layer of the rail is limited to the front's free cavity at
//   every height the front slides past it while closing, so the front still
//   drops straight on; ribs, key rails and internals notch the rail. The top 0.4 mm is
//   chamfered as a lead-in.
// - The corner snap grooves start 0.35 mm higher, so their lower lip bears on
//   the bead's lower slope when closed: the snaps pull the halves together
//   instead of leaving about 0.25 mm of lift.
include <clean-skin-print-led-window.scad>

rail_clear = 0.10;
rail_top = 10.4;
rail_dz = 0.2;
rail_lead = 0.4;
rail_inner = [34.65, 45.25, 4.05];   // same inner face as the existing rail
groove_lift = 0.35;                  // groove bottom 6.10 -> 6.45 (snap frame)
// corner-snap.scad is used, so its values are not visible here.
snap_groove_lo = 6.10;               // snap_lo - .10
snap_groove_depth = 0.30;            // snap_bite + .10

rail_sample = 0.05;
function rail_levels() = [for (z=[seam: rail_dz: rail_top-rail_dz/2]) z];
// While closing, every part of the front from the seam up to height z slides
// down past the rail at z, so the rail there is limited to the cavity at all
// of those heights; sampled finely enough for sloped fills.
function rail_samples(z) = [for (s=[seam+rail_sample/2: rail_sample: z+rail_dz+rail_sample/2]) s];

// Sliced from the exported closed-position front. Build order:
// front-assembled, then rail (clean-skin-print-firm-fit-rail.scad), then back.
module front_closed() { import("clean-skin-print-firm-fit-front-assembled.stl", convexity=10); }
// Free space inside the front at height z, kept 1.5 mm inside the outer
// surface so openings through the wall do not count as cavity.
module front_cavity(z) {
    render() difference() {
        offset(r=-1.5, $fn=12) hull() projection(cut=true) translate([0,0,-z]) front_closed();
        projection(cut=true) translate([0,0,-z]) front_closed();
    }
}
module rail_inner_2d() {
    offset(r=rail_inner[2]) square([rail_inner[0]-2*rail_inner[2], rail_inner[1]-2*rail_inner[2]], center=true);
}
module firm_rail() {
    lv = rail_levels();
    n = len(lv);
    difference() {
        union() for (k=[0:n-1]) {
            z0 = lv[k];
            lead = max(0, z0+rail_dz-(rail_top-rail_lead));
            translate([0,0,z0]) linear_extrude(rail_dz+.001)
                difference() {
                    offset(r=-rail_clear-lead, $fn=12)
                        intersection_for (s=rail_samples(z0)) front_cavity(s);
                    rail_inner_2d();
                }
        }
        internals_keepout();
        // The back's USB-C opening is 15 mm wide below the seam; nothing to
        // print the rail on there.
        box([-8.6,-27,0],[8.6,-22.3,20]);
    }
}

module groove_fill() {
    translate([0,0,snap_groove_lo-.01]) linear_extrude(groove_lift+.01) corner_band(snap_groove_depth+.01,0);
}

module front_base() {
    difference() {
        union() { clean_front(); led_refill(); raised() groove_fill(); }
        led_hole();
        end_mic_holes();
        sd_lip_cut();
    }
}

module print_rear() {
    difference() {
        union() {
            // The rail goes through the same 45 degree fill as the rest of the
            // back, so wherever it overhangs at the seam a fill grows under it.
            // Built by clean-skin-print-firm-fit-rail.scad (after the front).
            support_free(depth-seam+2) {
                union() { render() clean_rear(); import("clean-skin-print-firm-fit-rail.off", convexity=10); }
                render() rear_zone();
                envelope(0);
            }
            render() swell();
        }
        strap_slot();
    }
}

make_rail = false;
if (make_rail) firm_rail();
