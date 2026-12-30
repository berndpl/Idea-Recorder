// CC BY-SA 4.0. Third-party source and changes: see ../README.md.
part = "opened";

module reference_back() { import("third-party-back.stl",convexity=12); }
module reference_front() { import("third-party-front.stl",convexity=12); }

if (part == "opened") {
    color("#537b82") render(convexity=12) reference_back();
    color("#d8b78f") translate([47,0,0]) render(convexity=12) reference_front();
} else if (part == "back") reference_back();
else if (part == "front") reference_front();
