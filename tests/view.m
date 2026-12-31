#define PANEL_TEST
#import "../host/Panel.m"
#include <assert.h>
int main(int argc,char **argv) {
    @autoreleasepool {
        assert(argc==3);
        Click settings;
        Panel panel={0};
        assert(click_init(&settings,&panel,(PulseRate){44100,1,1000}));
        assert([previewWave(settings) writeToFile:@(argv[2]) atomically:NO]);
        Face *face=[[Face alloc] initWithFrame:NSMakeRect(0,0,1000,596)];
        [face send:PULSE_BUTTON index:12 value:1];
        [face send:PULSE_BUTTON index:15 value:1];
        NSBitmapImageRep *img=[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:1000 pixelsHigh:596 bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
        NSGraphicsContext.currentContext=[NSGraphicsContext graphicsContextWithBitmapImageRep:img];
        NSAffineTransform *t=[NSAffineTransform transform];
        [t translateXBy:0 yBy:596]; [t scaleXBy:1 yBy:-1]; [t concat];
        NSGraphicsContext.currentContext=[NSGraphicsContext graphicsContextWithCGContext:NSGraphicsContext.currentContext.CGContext flipped:YES];
        [face drawRect:face.bounds];
        NSUInteger pixel[4];
        [img getPixel:pixel atX:141 y:477];
        assert(pixel[1]>240 && pixel[0]<100);
        assert([[img representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:@(argv[1]) atomically:NO]);
    }
}
