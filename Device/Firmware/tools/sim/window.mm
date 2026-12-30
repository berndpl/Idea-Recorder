#import <AppKit/AppKit.h>

#include "tools/sim/window.h"

static window::Hooks hooks;

@interface Glass : NSView
@end
@implementation Glass
- (BOOL)isFlipped { return YES; }
- (void)drawRect:(NSRect)r {
  (void)r;
  const gfx::Canvas c = hooks.glass();
  NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr pixelsWide:200 pixelsHigh:200 bitsPerSample:8 samplesPerPixel:1
      hasAlpha:NO isPlanar:NO colorSpaceName:NSCalibratedWhiteColorSpace bytesPerRow:200 bitsPerPixel:8];
  for (int y = 0; y < 200; y++)
    for (int x = 0; x < 200; x++) rep.bitmapData[y * 200 + x] = c.black(x, y) ? 25 : 232;
  NSImage* image = [[NSImage alloc] initWithSize:NSMakeSize(200, 200)];
  [image addRepresentation:rep];
  NSGraphicsContext.currentContext.imageInterpolation = NSImageInterpolationNone;
  [image drawInRect:self.bounds fromRect:NSZeroRect operation:NSCompositingOperationCopy fraction:1 respectFlipped:YES hints:nil];
}
@end

@interface Key : NSButton
@property BOOL lower;
@end
@implementation Key
- (void)mouseDown:(NSEvent*)e {
  (void)e;
  [self highlight:YES];
  hooks.button(self.lower, true);
  while (NSEvent* next = [self.window nextEventMatchingMask:NSEventMaskLeftMouseUp | NSEventMaskLeftMouseDragged])
    if (next.type == NSEventTypeLeftMouseUp) break;
  [self highlight:NO];
  hooks.button(self.lower, false);
}
@end

@interface Body : NSView
@end
@implementation Body
- (BOOL)acceptsFirstResponder { return YES; }
- (void)key:(NSEvent*)e down:(BOOL)down {            // two real keys, so that both can be held together
  if (e.isARepeat) return;
  if (e.keyCode == 126 || e.keyCode == 0) hooks.button(false, down);      // up arrow or A: the upper button
  if (e.keyCode == 125 || e.keyCode == 6) hooks.button(true, down);       // down arrow or Z: the lower button
}
- (void)keyDown:(NSEvent*)e { [self key:e down:YES]; }
- (void)keyUp:(NSEvent*)e { [self key:e down:NO]; }
@end

@interface Quit : NSObject <NSWindowDelegate>
@end
@implementation Quit
- (void)windowWillClose:(NSNotification*)n {
  (void)n;
  hooks.closed();
  [NSApp stop:nil];
}
@end

void window::run(const Hooks& h) {
  hooks = h;
  @autoreleasepool {
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    NSWindow* w = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 560, 440)
        styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable backing:NSBackingStoreBuffered defer:NO];
    w.title = @"Ideas Recorder (simulated)";
    Body* body = [[Body alloc] initWithFrame:NSMakeRect(0, 0, 560, 440)];
    Glass* glass = [[Glass alloc] initWithFrame:NSMakeRect(20, 20, 400, 400)];
    [body addSubview:glass];
    NSString* names[] = {@"Upper", @"Lower"};
    for (int i = 0; i < 2; i++) {
      Key* key = [[Key alloc] initWithFrame:NSMakeRect(440, i ? 110 : 270, 100, 60)];
      key.title = names[i], key.lower = i == 1, key.bezelStyle = NSBezelStyleRegularSquare;
      [body addSubview:key];
    }
    NSTextField* light = [NSTextField labelWithString:@""];
    light.frame = NSMakeRect(440, 380, 100, 20);
    [body addSubview:light];
    NSTextField* hint = [NSTextField wrappingLabelWithString:@"Keys: A or up arrow, Z or down arrow"];
    hint.frame = NSMakeRect(440, 20, 105, 60), hint.font = [NSFont systemFontOfSize:11];
    [body addSubview:hint];
    w.contentView = body;
    static Quit* quit = [Quit new];
    w.delegate = quit, w.releasedWhenClosed = NO;
    [w center], [w makeKeyAndOrderFront:nil], [w makeFirstResponder:body];
    [NSApp activateIgnoringOtherApps:YES];
    [NSTimer scheduledTimerWithTimeInterval:0.05 repeats:YES block:^(NSTimer* t) {
      (void)t;
      glass.needsDisplay = YES;
      glass.frameCenterRotation = hooks.turn() == 2 ? 180 : hooks.turn() == 1 ? 90 : 0;
      light.stringValue = hooks.light() ? @"● recording" : @"";
      light.textColor = NSColor.systemGreenColor;
    }];
    [NSApp run];
  }
}
