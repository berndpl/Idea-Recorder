// Print-ready clean skin with a straight strap slot in a smooth swell. One
// straight pill-shaped bore runs at 45 degrees through the lower outside edge
// of the -X side (strap in at the side, out through the floor), inspired by
// the reinforced Anchor slot on the Pala Note case. The swell that carries it
// is the case's own wall profile pushed outward with cosine falloffs along
// the edge and up the side, so it meets the wall tangentially with no crease
// and keeps a rounded bottom edge. No inside housing.
include <clean-skin-print.scad>

slot_w = 5;           // along the case edge
slot_t = 3;           // across the bore
slot_angle = 45;      // from vertical; its 45 degree roof prints without support
slot_inner_x = -16.8; // inner face of the bore at the bed; 1.2 mm of wall stays to the cavity

swell_d = 2.2;        // peak outward offset at the bottom edge
swell_flat = 2.5;     // half-length along the edge at full offset
swell_fade = 4.5;     // cosine fade to the wall beyond that
swell_z_full = 2.5;   // full offset up to here
swell_z_top = 7.0;    // faded to zero here, under the seam
swell_round = 0.8;    // bottom edge radius under the slot (env_edge_r elsewhere)
swell_in = 1.3;       // how far the swell body reaches into the solid wall
swell_ny = 96;
swell_nz = 40;
swell_tuck = 0.015;   // faded edges sit on, not over, the faceted envelope (chord error < 0.01)

// Envelope sizes (envelope.scad is used, so its variables are not visible).
env_w = 43.4;
env_l = 51.8;
env_plan_r = 9;
env_edge_r = 2.4;

module eyelet_boss() {}
module eyelet_tunnel() {}    // the curved channel of earlier versions is replaced

function ease(t) = t <= 0 ? 1 : t >= 1 ? 0 : (1+cos(180*t))/2;
function swell_cy(y) = ease((abs(y-eye_y)-swell_flat)/swell_fade);
function swell_cz(z) = ease((z-swell_z_full)/(swell_z_top-swell_z_full));
// Plan radius of the envelope at height z for bottom edge radius r.
function env_rho(z, r) = env_plan_r - r + (z < r ? sqrt(max(0, r*r-(r-z)*(r-z))) : r);
// -X surface of the envelope at (y, z), following the R9 plan corners.
function env_x(y, z, r) =
    let(cy = env_l/2-env_plan_r, dy = max(0, abs(y)-cy), rho = env_rho(z, r))
    -(env_w/2-env_plan_r) - sqrt(max(0, rho*rho-dy*dy));
function swell_x(y, z) =
    let(c = swell_cy(y), r = env_edge_r-(env_edge_r-swell_round)*c)
    let(k = c*swell_cz(z)) env_x(y, z, r) - swell_d*k + swell_tuck*(1-k);

module swell() {
    y0 = eye_y-swell_flat-swell_fade;
    dy = 2*(swell_flat+swell_fade)/swell_ny;
    dz = swell_z_top/swell_nz;
    for (i=[0:swell_ny-1], j=[0:swell_nz-1]) {
        ys = [y0+i*dy, y0+(i+1)*dy];
        zs = [j*dz, (j+1)*dz];
        hull() polyhedron(
            points=[for (y=ys, z=zs) [swell_x(y,z), y, z],
                    for (y=ys, z=zs) [env_x(y, z, env_edge_r)+swell_in, y, z]],
            faces=[[0,1,3,2],[4,6,7,5],[0,4,5,1],[2,3,7,6],[0,2,6,4],[1,5,7,3]]);
    }
}
module slot_section() {
    hull() for (v=[-1,1]) translate([0,v*(slot_w-slot_t)/2]) circle(d=slot_t,$fn=48);
}
// Axis crosses the bed plane half a bore (measured along x) outside slot_inner_x.
module strap_slot() {
    translate([slot_inner_x - slot_t/2/cos(slot_angle), eye_y, 0])
        rotate([0,-slot_angle,0]) translate([0,0,-5]) linear_extrude(25) slot_section();
}
module eyelet_tunnel_printable() { strap_slot(); }

module print_rear() {
    difference() {
        union() {
            support_free(depth-seam+2) { render() clean_rear(); render() rear_zone(); envelope(0); }
            render() swell();
        }
        strap_slot();
    }
}
