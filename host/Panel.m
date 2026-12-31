#import <Cocoa/Cocoa.h>
#include "click.h"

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
// Fresh four-bar export. The preview transport and mute state are untouched.
static NSData *previewWave(Click settings) {
    Panel p={0};
    Click c;
    click_init(&c,&p,(PulseRate){44100,1,1000});
    c.bpm100=settings.bpm100;
    c.accent=settings.accent;
    c.level=settings.level;
    c.muted=0;
    c.running=1;
    c.phase=c.period;
    uint32_t frames=(uint32_t)((16*c.period+c.bpm100-1)/c.bpm100);
    uint32_t bytes=frames*3, padding=bytes&1;
    NSMutableData *data=[NSMutableData dataWithLength:44+bytes+padding];
    uint8_t *dst=data.mutableBytes;
    memcpy(dst,"RIFF....WAVEfmt ",16);
    uint32_t fields[]={36+bytes+padding,16,0x00010001,44100,132300,0x00180003,bytes};
    int offsets[]={4,16,20,24,28,32,40};
    for(int i=0;i<7;i++) for(int j=0;j<4;j++) dst[offsets[i]+j]=fields[i]>>(8*j);
    memcpy(dst+36,"data",4);
    for(uint32_t i=0;i<frames;i+=64) {
        int32_t mono[64];
        uint32_t n=MIN(64,frames-i);
        click_render(&c,mono,NULL,n);
        for(uint32_t k=0;k<n;k++)
            for(int j=0;j<3;j++) dst[44+3*(i+k)+j]=(uint32_t)mono[k]>>(8*j);
    }
    return data;
}
@interface Face : NSView {
    Panel panel;
    Click click;
    uint64_t epoch;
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
- (instancetype)initWithFrame:(NSRect)frame {
    if ((self=[super initWithFrame:frame])) {
        epoch=now();
        click_init(&click,&panel,(PulseRate){44100,1,1000});
    }
    return self;
}
- (void)advanceTo:(uint64_t)ms {
    uint64_t frame=(ms-epoch)*441/10;
    if (frame<=click.frame) return;
    // Do not run a large backlog on the UI thread after a laptop sleeps.
    if (frame-click.frame>441000) {
        epoch=ms;
        click_init(&click,&panel,(PulseRate){44100,1,1000});
        self.needsDisplay=YES;
        return;
    }
    unsigned beat=click.beat;
    click_render(&click,NULL,NULL,(uint32_t)(frame-click.frame));
    if(beat!=click.beat) self.needsDisplay=YES;
}
- (BOOL)isFlipped {return YES;}
- (BOOL)acceptsFirstResponder {return YES;}
- (void)send:(PulseKind)kind index:(int)i value:(int)v {
    PulseEvent e={now(),0,kind,i,v};
    [self advanceTo:e.tick];
    click_input(&click,&panel,&e,e.tick);
    self.needsDisplay=YES;
}
- (void)poll:(NSTimer *)timer {
    [self advanceTo:now()];
    Gesture old=panel.gesture;
    panel_advance(&panel,now());
    if(old!=panel.gesture) self.needsDisplay=YES;
}
- (void)clearInputs:(NSNotification *)note {
    // Cancel held inputs without synthesizing a transport tap.
    panel.down=panel.held=panel.joined=0;
    panel.gesture=READY;
    self.needsDisplay=YES;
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
- (void)exportClick {
    if(click.muted || !click.level) {
        NSAlert *a=[NSAlert new];
        a.messageText=@"Unmute with C and raise LEVEL before exporting.";
        [a beginSheetModalForWindow:self.window completionHandler:nil];
        return;
    }
    Click snapshot=click;
    NSSavePanel *save=[NSSavePanel savePanel];
    save.nameFieldStringValue=@"Pulse-click.wav";
    [save beginSheetModalForWindow:self.window completionHandler:^(NSModalResponse response){
        if(response!=NSModalResponseOK) return;
        NSError *error=nil;
        if(![previewWave(snapshot) writeToURL:save.URL options:NSDataWritingAtomic error:&error])
            [NSApp presentError:error];
    }];
}
- (void)mouseDown:(NSEvent *)e {
    NSPoint pt=[self convertPoint:e.locationInWindow fromView:nil];
    if(NSPointInRect(pt,NSMakeRect(376,275,98,39))) {
        [self exportClick];
        return;
    }
    for(int i=0;i<21;i++) if(NSPointInRect(pt,rect(i))) {
        mouse=i+1; origin=pt.y; moved=NO;
        if(i>=16) initial=i==17 ? (int)click.bpm100 : panel.knob[i-16];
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
    if(i==1) {
        int delta=(int)dy*100;
        if(e.modifierFlags & NSEventModifierFlagShift) delta=(int)dy*10;
        [self send:PULSE_ENCODER index:1 value:(initial+delta-(int)click.bpm100)/10];
        return;
    }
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
    title([NSString stringWithFormat:@"%u.%02u BPM",click.bpm100/100,click.bpm100%100],
          536,36,21,0xffffff);
    title(click.running?@"RUN":@"STOP",666,40,16,click.running?0x43ffd0:0xbfc3ca);
    title(click.muted?@"MUTED":@"CLICK",747,40,16,click.muted?0xffca70:0x43ffd0);
    for(int b=0;b<4;b++)
        fill(NSMakeRect(814+35*b,41,27,15),4,click.running && click.beat==b+1u ?
             (b?0x43ffd0:0xffca70):0x424551);
    fill(NSMakeRect(376,275,98,39),7,0x244840);
    title(@"4 BARS WAV",425,287,13,0x68ffda);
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
        title(@[@"PARA",@"TEMPO",@"ACCENT",@"LEVEL",@"MASTER"][i],NSMidX(r),188,14,0xffffff);
    }
    for(int i=0;i<4;i++) {
        NSRect r=rect(i+12);
        title([NSString stringWithUTF8String:panel_names[12+i]],NSMidX(r)-32,377,23,0xffffff);
        title(@[@"RUN",@"TAP",@"MUTE",@"BEAT 1"][i],NSMidX(r)+12,382,15,0xffe7df);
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
    title(@"OFFLINE PREVIEW   •   C UNMUTES   •   A STARTS   •   DRAG / SCROLL KNOBS   •   A + D RESERVED",500,545,13,0xffe7df);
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
