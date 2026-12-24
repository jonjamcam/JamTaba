#import <Cocoa/Cocoa.h>
#include <QMacNativeWidget>

void attachMacView(QMacNativeWidget* container, void* parent, int width, int height)
{
    NSView* view = container->nativeView();
    NSView* host = static_cast<NSView*>(parent);
    if ([view superview] != host) {
        [view removeFromSuperview];
        [host addSubview:view];
    }
    [view setFrame:NSMakeRect(0, 0, width, height)];
    [view setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
}

void detachMacView(QMacNativeWidget* container)
{
    [container->nativeView() removeFromSuperview];
}
