#import <Cocoa/Cocoa.h>
#include "panel.h"

static NSRect rect(int i) {
    if(i<2) return NSMakeRect(382,112+84*i,86,54);
    if(i<12) return NSMakeRect(498+(i-2)%5*97,236+(i-2)/5*61,82,46);
    if(i<16) return NSMakeRect(94+239*(i-12),430,94,94);
    return NSMakeRect(496+97*(i-16),94,86,86);
}
static NSColor *ink(unsigned c) {
    return [NSColor colorWithSRGBRed:(c>>16)/255. green:(c>>8&255)/255. blue:(c&255)/255. alpha:1];
}
static void fill(NSRect r,CGFloat radius,unsigned c) {
    [ink(c) setFill];
    [[NSBezierPath bezierPathWithRoundedRect:r xRadius:radius yRadius:radius] fill];
}
static void title(NSString *s,CGFloat x,CGFloat y,CGFloat size,unsigned c) {
    NSDictionary *attrs=@{NSFontAttributeName:[NSFont monospacedSystemFontOfSize:size weight:NSFontWeightBold],
                          NSForegroundColorAttributeName:ink(c)};
    [s drawAtPoint:NSMakePoint(x-[s sizeWithAttributes:attrs].width/2,y) withAttributes:attrs];
}
static uint64_t now(void) { return (uint64_t)(NSProcessInfo.processInfo.systemUptime*1000); }
@interface Face : NSView {
    Panel panel;
    PanelFrame lcd;
    uint8_t rgba[240][320][4];
    NSInteger mouse;
    CGFloat origin;
    int initial;
    BOOL moved, push;
    uint32_t keys;
}
@end
@implementation Face
- (BOOL)isFlipped {return YES;}
- (BOOL)acceptsFirstResponder {return YES;}
- (void)send:(PulseKind)kind index:(int)i value:(int)v {
    PulseEvent e={now(),0,kind,i,v};
    panel_input(&panel,&e,e.tick);
    self.needsDisplay=YES;
}
- (void)poll:(NSTimer *)timer {
    Gesture old=panel.gesture;
    panel_advance(&panel,now());
    if(old!=panel.gesture) self.needsDisplay=YES;
}
- (void)clearInputs:(NSNotification *)note {
    for(int i=0;i<KEY_COUNT;i++) [self send:PULSE_BUTTON index:i value:0];
    keys=0; mouse=0;
}
- (void)key:(NSEvent *)e pressed:(BOOL)pressed {
    NSString *s=e.charactersIgnoringModifiers.lowercaseString;
    if(s.length!=1) return;
    NSUInteger i=[@"hs1234567890abcd " rangeOfString:s].location;
    if(i==NSNotFound) return;
    if(pressed) keys|=1u<<i; else keys&=~(1u<<i);
    [self send:PULSE_BUTTON index:(int)i value:pressed || (mouse==(NSInteger)i+1 && push)];
}
- (void)keyDown:(NSEvent *)e {if(!e.isARepeat) [self key:e pressed:YES];}
- (void)keyUp:(NSEvent *)e {[self key:e pressed:NO];}
- (void)mouseDown:(NSEvent *)e {
    NSPoint pt=[self convertPoint:e.locationInWindow fromView:nil];
    for(int i=0;i<21;i++) if(NSPointInRect(pt,rect(i))) {
        mouse=i+1; origin=pt.y; moved=NO;
        if(i>=16) initial=panel.knob[i-16];
        push=i<16 || (i==16 && NSPointInRect(pt,NSInsetRect(rect(i),22,22)));
        if(push) [self send:PULSE_BUTTON index:i value:1];
        return;
    }
}
- (void)mouseDragged:(NSEvent *)e {
    if(mouse<17 || push) return;
    int i=(int)mouse-17;
    CGFloat dy=origin-[self convertPoint:e.locationInWindow fromView:nil].y;
    if(!moved && fabs(dy)<3) return;
    moved=YES;
    int value=initial+(int)(dy*(i==4?8:1));
    if(i==4) [self send:PULSE_ADC index:0 value:value];
    else [self send:PULSE_ENCODER index:i value:value-panel.knob[i]];
}
- (void)mouseUp:(NSEvent *)e {
    int i=(int)mouse-1; mouse=0;
    if(push && i>=0 && i<=16 && !(keys&(1u<<i))) [self send:PULSE_BUTTON index:i value:0];
}
- (void)scrollWheel:(NSEvent *)e {
    NSPoint pt=[self convertPoint:e.locationInWindow fromView:nil];
    int d=e.scrollingDeltaY>0?1:-1;
    if(!e.scrollingDeltaY) return;
    for(int i=0;i<5;i++) if(NSPointInRect(pt,rect(16+i))) {
        if(i==4) [self send:PULSE_ADC index:0 value:panel.knob[4]+8*d];
        else [self send:PULSE_ENCODER index:i value:d];
    }
}
- (void)drawRect:(NSRect)dirty {
    panel_render(&panel,&lcd);
    fill(self.bounds,0,0x101215);
    fill(NSMakeRect(10,12,980,574),23,0x68101b);
    fill(NSMakeRect(10,6,980,569),23,0xbe2030);
    fill(NSMakeRect(23,19,954,346),13,0x191b20);
    title(@"P U L S E    /    01",190,36,17,0xf4eadf);
    title(@"TANK PRO     •     CONTROL MONITOR",728,40,17,0xbfc3ca);
    fill(NSMakeRect(35,72,336,256),9,0x050608);
    for(int y=0;y<240;y++) for(int x=0;x<320;x++) {
        unsigned c=lcd.pixels[y][x];
        uint8_t *b=rgba[y][x];
        b[0]=(c>>11)*255/31; b[1]=(c>>5&63)*255/63; b[2]=(c&31)*255/31; b[3]=255;
    }
    unsigned char *planes[]={&rgba[0][0][0]};
    NSBitmapImageRep *rep=[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:planes pixelsWide:320 pixelsHigh:240 bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:1280 bitsPerPixel:32];
    NSGraphicsContext.currentContext.imageInterpolation=NSImageInterpolationNone;
    [rep drawInRect:NSMakeRect(43,80,320,240) fromRect:NSZeroRect operation:NSCompositingOperationCopy fraction:1 respectFlipped:YES hints:nil];
    for(int i=0;i<12;i++) {
        NSRect r=rect(i);
        BOOL on=lcd.buttons&(1<<i);
        fill(NSOffsetRect(r,0,4),7,0x08090b);
        fill(r,7,on?0x43ffd0:0x373a41);
        title([NSString stringWithUTF8String:panel_names[i]],NSMidX(r),NSMidY(r)-7,14,on?0x13251d:0xffffff);
        title([@"HS1234567890" substringWithRange:NSMakeRange(i,1)],NSMinX(r)+9,NSMinY(r)+2,9,0x9298a4);
    }
    for(int i=0;i<5;i++) {
        NSRect r=rect(i+16);
        fill(NSInsetRect(r,-4,-4),47,0x08090a);
        fill(r,43,(i==0 && (panel.down&(1<<16)))?0x42ffcd:0x565963);
        fill(NSInsetRect(r,3,3),40,0x252830);
        if(!i) {
            fill(NSInsetRect(r,22,22),21,0x40434b);
            title(@"PUSH",NSMidX(r),NSMidY(r)-6,10,0xffffff);
        }
        double angle=(panel.knob[i]/(i==4?1023.:127.)-.5)*4.7;
        fill(NSMakeRect(NSMidX(r)+31*sin(angle)-4,NSMidY(r)-31*cos(angle)-4,8,8),4,0xffcb70);
        title([NSString stringWithUTF8String:panel_names[17+i]],NSMidX(r),188,14,0xffffff);
    }
    for(int i=0;i<4;i++) {
        NSRect r=rect(i+12);
        title([NSString stringWithUTF8String:panel_names[12+i]],NSMidX(r),377,23,0xffffff);
        for(int j=0;j<3;j++) {
            unsigned c=lcd.rgb[i*3+j];
            fill(NSMakeRect(NSMidX(r)-26+j*18,411,16,6),3,c?c:0x751523);
        }
        fill(NSOffsetRect(r,0,5),47,0x841122);
        fill(r,47,0x242329);
        fill(NSInsetRect(r,6,6),41,0xb0b4bc);
        fill(NSInsetRect(r,14,14),33,0x474952);
        fill(NSInsetRect(r,19,19),28,lcd.rgb[i*3]?0x42ffcd:0xe2e4e8);
    }
    title(@"DRAG / SCROLL KNOBS    •    SPACE  PARA    •    H + S    /    A + D  RESERVED    •    HOLD  600 ms",500,545,13,0xffe7df);
}
@end

@interface Lab : NSObject <NSApplicationDelegate,NSWindowDelegate>
@property(strong) NSWindow *window;
@end
@implementation Lab
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender {return YES;}
- (void)applicationDidFinishLaunching:(NSNotification *)note {
    NSRect bounds=NSMakeRect(0,0,1000,596);
    self.window=[[NSWindow alloc] initWithContentRect:bounds styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskResizable|NSWindowStyleMaskMiniaturizable backing:NSBackingStoreBuffered defer:NO];
    self.window.delegate=self;
    self.window.releasedWhenClosed=NO;
    self.window.title=@"Pulse   /   TANK PRO Lab     —     Offline";
    self.window.contentAspectRatio=bounds.size;
    self.window.contentMinSize=NSMakeSize(650,387.4);
    Face *face=[[Face alloc] initWithFrame:bounds];
    self.window.contentView=face;
    [self.window center];
    [self.window makeKeyAndOrderFront:nil];
    [self.window makeFirstResponder:face];
    [NSNotificationCenter.defaultCenter addObserver:face selector:@selector(clearInputs:) name:NSWindowDidResignKeyNotification object:self.window];
    NSTimer *timer=[NSTimer timerWithTimeInterval:.025 target:face selector:@selector(poll:) userInfo:nil repeats:YES];
    [NSRunLoop.mainRunLoop addTimer:timer forMode:NSRunLoopCommonModes];
    [NSApp activateIgnoringOtherApps:YES];
}
- (void)windowDidResize:(NSNotification *)note {
    self.window.contentView.bounds=NSMakeRect(0,0,1000,596);
}
@end
#ifndef PANEL_TEST
int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        __attribute__((objc_precise_lifetime)) Lab *lab=[Lab new];
        NSApp.delegate=lab;
        [NSApp run];
    }
    return 0;
}
#endif
