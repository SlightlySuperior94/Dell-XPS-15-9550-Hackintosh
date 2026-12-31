/* cam_preview.h - live camera preview for the Camera section, header-free (no SDK), i386 + x86_64, 10.4.9 - 26.
 * Plain C through the Objective-C runtime; frameworks are dlopen'ed, so nothing links at build time.
 *   10.7+ with AVFoundation: AVCaptureSession + AVCaptureVideoPreviewLayer added to the view's layer.
 *   otherwise (10.4.9 with QuickTime 7.2 - 10.6, or 32-bit hosts without AVFoundation): QTCaptureSession + QTCaptureView
 *   added as a subview.
 *   10.14+: never asks for camera access from System Preferences (a host without NSCameraUsageDescription is killed by
 *   TCC). If access is not already granted (authorizationStatusForMediaType: 3), camPreviewStart returns
 *   CAMP_NEEDS_ACCESS: show "Open Photo Booth" instead.
 * Rules (idle-sleep, LED): start only while the Camera tab is visible; stop when the tab changes, the pane closes
 * (willUnselect) or the window hides. The session takes no power assertion. Manual retain/release.
 *
 *   CamPreview p; int r = camPreviewStart(&p, nsView, width, height, mirror);   CAMP_OK ... ; camPreviewStop(&p);
 *   camPreviewMirror(&p, on) flips the preview only (AV path; QTCaptureView has no mirror: no-op there).
 */
#ifndef CAM_PREVIEW_H
#define CAM_PREVIEW_H

#ifndef CAMP_HAVE_DECLS
typedef struct objc_object *id;
typedef struct objc_selector *SEL;
extern id objc_getClass(const char *);
extern SEL sel_registerName(const char *);
extern void objc_msgSend(void);                  /* always called through a cast below */
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
#endif

#if defined(__LP64__) && __LP64__
typedef double CampFloat;
#else
typedef float CampFloat;
#endif
typedef struct { CampFloat x, y, w, h; } CampRect;   /* NSRect / CGRect */

enum { CAMP_OK = 0, CAMP_NO_CAMERA = 1, CAMP_NO_FRAMEWORK = 2, CAMP_NEEDS_ACCESS = 3, CAMP_FAILED = 4 };

typedef struct {
    int kind;                                    /* 0 none, 1 AV, 2 QT */
    id session, input, layer, view, dev;         /* view: QTCaptureView, dev: opened QTCaptureDevice (QT path) */
} CamPreview;

#define CAMP_SEL(s) sel_registerName(s)          /* sel-ok: every use passes a literal */
typedef id (*CampMsg0)(id, SEL);
typedef id (*CampMsg1)(id, SEL, id);
typedef id (*CampMsg2)(id, SEL, id, id *);
typedef id (*CampMsgL)(id, SEL, long);
typedef id (*CampMsgC)(id, SEL, signed char);
typedef id (*CampMsgR)(id, SEL, CampRect);
typedef long (*CampMsgRetL)(id, SEL, id);
typedef signed char (*CampMsgRetB)(id, SEL, SEL);
typedef signed char (*CampMsgRetB1)(id, SEL, id);
typedef signed char (*CampMsgRetB2)(id, SEL, id, id *);
#define CAMP0(o, s) ((CampMsg0)objc_msgSend)((id)(o), CAMP_SEL(s))
#define CAMP1(o, s, a) ((CampMsg1)objc_msgSend)((id)(o), CAMP_SEL(s), (id)(a))
#define CAMP_RESPONDS(o, s) (((CampMsgRetB)objc_msgSend)((id)(o), CAMP_SEL("respondsToSelector:"), CAMP_SEL(s)) != 0)

/* AV: startRunning and stopRunning block until the camera answers (seconds with a slow or stuck one), so they go through one
 * serial queue, in order, each with its own hold on the session. GCD is there wherever AVFoundation is (10.7); if it can't be
 * found they run here. The layer and all of QTKit stay on the main thread. */
static void campRun(void *s) { CAMP0(s, "startRunning"); CAMP0(s, "release"); }
static void campHalt(void *s) { CAMP0(s, "stopRunning"); CAMP0(s, "release"); }
static void campLater(id s, void (*f)(void *)) {
    static void *q;
    static void (*run)(void *, void *, void (*)(void *));
    if (!q) {
        void *l = dlopen("/usr/lib/libSystem.B.dylib", 1);
        void *(*make)(const char *, void *) = l ? (void *(*)(const char *, void *))dlsym(l, "dispatch_queue_create") : 0;
        run = l ? (void (*)(void *, void *, void (*)(void *)))dlsym(l, "dispatch_async_f") : 0;
        if (make && run) q = make("camera-preview", 0);
    }
    CAMP0(s, "retain");
    if (q) run(q, (void *)s, f);
    else f((void *)s);
}

static id campSym(void *lib, const char *name) {          /* an NSString * constant exported by a framework */
    id *p = lib ? (id *)dlsym(lib, name) : 0;
    return p ? *p : 0;
}

static void campFlip(CamPreview *p, int on) {
    if (p->kind != 1 || !p->layer || !CAMP_RESPONDS(p->layer, "connection")) return;
    id c = CAMP0(p->layer, "connection");
    if (!c || !CAMP_RESPONDS(c, "setVideoMirrored:")) return;
    if (CAMP_RESPONDS(c, "setAutomaticallyAdjustsVideoMirroring:"))
        ((CampMsgC)objc_msgSend)(c, CAMP_SEL("setAutomaticallyAdjustsVideoMirroring:"), 0);
    ((CampMsgC)objc_msgSend)(c, CAMP_SEL("setVideoMirrored:"), on ? 1 : 0);
}
static void camPreviewMirror(CamPreview *p, int on) { campFlip(p, on); }

static int campStartAV(CamPreview *p, id view, CampFloat w, CampFloat h, int mirror) {
    void *av = dlopen("/System/Library/Frameworks/AVFoundation.framework/AVFoundation", 1);
    dlopen("/System/Library/Frameworks/QuartzCore.framework/QuartzCore", 1);
    id S = objc_getClass("AVCaptureSession"), D = objc_getClass("AVCaptureDevice");
    id I = objc_getClass("AVCaptureDeviceInput"), L = objc_getClass("AVCaptureVideoPreviewLayer");
    id video = campSym(av, "AVMediaTypeVideo");
    if (!S || !D || !I || !L || !video || !CAMP_RESPONDS(view, "setWantsLayer:") || !CAMP_RESPONDS(view, "layer"))
        return CAMP_NO_FRAMEWORK;
    if (CAMP_RESPONDS(D, "authorizationStatusForMediaType:") &&
        ((CampMsgRetL)objc_msgSend)(D, CAMP_SEL("authorizationStatusForMediaType:"), video) != 3)
        return CAMP_NEEDS_ACCESS;               /* 10.14+: never prompt from the pane's host */
    id dev = CAMP1(D, "defaultDeviceWithMediaType:", video);
    if (!dev) return CAMP_NO_CAMERA;
    id in = ((CampMsg2)objc_msgSend)(I, CAMP_SEL("deviceInputWithDevice:error:"), dev, 0);
    if (!in) return CAMP_FAILED;
    id s = CAMP0(CAMP0(S, "alloc"), "init");
    if (!s) return CAMP_FAILED;
    id preset = campSym(av, "AVCaptureSessionPreset640x480");
    if (preset && ((CampMsgRetB1)objc_msgSend)(s, CAMP_SEL("canSetSessionPreset:"), preset))
        CAMP1(s, "setSessionPreset:", preset);
    if (!((CampMsgRetB1)objc_msgSend)(s, CAMP_SEL("canAddInput:"), in)) {
        CAMP0(s, "release");
        return CAMP_FAILED;
    }
    CAMP1(s, "addInput:", in);
    id layer = CAMP1(L, "layerWithSession:", s);
    if (!layer) {
        CAMP0(s, "release");
        return CAMP_FAILED;
    }
    CAMP0(layer, "retain");
    ((CampMsgC)objc_msgSend)(view, CAMP_SEL("setWantsLayer:"), 1);
    id root = CAMP0(view, "layer");
    CampRect r = {0, 0, w, h};
    ((CampMsgR)objc_msgSend)(layer, CAMP_SEL("setFrame:"), r);
    ((CampMsgL)objc_msgSend)(layer, CAMP_SEL("setAutoresizingMask:"), 2 | 16);   /* width + height sizable */
    if (root) CAMP1(root, "addSublayer:", layer);
    p->kind = 1; p->session = s; p->layer = layer;
    campFlip(p, mirror);
    campLater(s, campRun);
    return CAMP_OK;
}

static int campStartQT(CamPreview *p, id view, CampFloat w, CampFloat h) {
    void *qt = dlopen("/System/Library/Frameworks/QTKit.framework/QTKit", 1);
    id S = objc_getClass("QTCaptureSession"), D = objc_getClass("QTCaptureDevice");
    id I = objc_getClass("QTCaptureDeviceInput"), V = objc_getClass("QTCaptureView");
    id video = campSym(qt, "QTMediaTypeVideo");
    if (!S || !D || !I || !V || !video) return CAMP_NO_FRAMEWORK;
    id dev = CAMP1(D, "defaultInputDeviceWithMediaType:", video);
    if (!dev) return CAMP_NO_CAMERA;
    id err = 0;
    if (!((CampMsgRetB1)objc_msgSend)(dev, CAMP_SEL("open:"), (id)&err)) return CAMP_FAILED;
    id in = CAMP1(CAMP0(I, "alloc"), "initWithDevice:", dev);
    id s = CAMP0(CAMP0(S, "alloc"), "init");
    if (!in || !s || !((CampMsgRetB2)objc_msgSend)(s, CAMP_SEL("addInput:error:"), in, &err)) {
        if (in) CAMP0(in, "release");
        if (s) CAMP0(s, "release");
        CAMP0(dev, "close");
        return CAMP_FAILED;
    }
    CampRect r = {0, 0, w, h};
    id v = ((CampMsgR)objc_msgSend)(CAMP0(V, "alloc"), CAMP_SEL("initWithFrame:"), r);
    if (!v) {
        CAMP0(in, "release");
        CAMP0(s, "release");
        CAMP0(dev, "close");
        return CAMP_FAILED;
    }
    CAMP1(v, "setCaptureSession:", s);
    ((CampMsgL)objc_msgSend)(v, CAMP_SEL("setAutoresizingMask:"), 2 | 16);
    CAMP1(view, "addSubview:", v);
    p->kind = 2; p->session = s; p->input = in; p->view = v; p->dev = dev;
    CAMP0(s, "startRunning");
    return CAMP_OK;
}

/* view: the NSView to fill (its own bounds: width x height). Returns CAMP_*. */
static int camPreviewStart(CamPreview *p, void *view, double width, double height, int mirror) {
    p->kind = 0; p->session = p->input = p->layer = p->view = p->dev = 0;
    if (!view) return CAMP_FAILED;
    int r = campStartAV(p, (id)view, (CampFloat)width, (CampFloat)height, mirror);
    if (r == CAMP_NO_FRAMEWORK)
        r = campStartQT(p, (id)view, (CampFloat)width, (CampFloat)height);
    return r;
}

static void camPreviewStop(CamPreview *p) {
    if (p->session && p->kind == 1) campLater(p->session, campHalt);
    else if (p->session) CAMP0(p->session, "stopRunning");
    if (p->layer) {
        CAMP0(p->layer, "removeFromSuperlayer");
        CAMP0(p->layer, "release");
    }
    if (p->view) {
        CAMP1(p->view, "setCaptureSession:", 0);
        CAMP0(p->view, "removeFromSuperview");
        CAMP0(p->view, "release");
    }
    if (p->input) CAMP0(p->input, "release");
    if (p->session) CAMP0(p->session, "release");
    if (p->dev) CAMP0(p->dev, "close");
    p->kind = 0; p->session = p->input = p->layer = p->view = p->dev = 0;
}

#endif
