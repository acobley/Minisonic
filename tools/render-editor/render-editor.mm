//------------------------------------------------------------------------
// Minisonic - draw the real editor into a PNG, with no window (macOS)
//
// Builds the editor exactly as a host would - the same MinisonicController
// and MinisonicEditor::buildViews() - into a CFrame that is never opened,
// and draws it into VSTGUI's CoreGraphics offscreen context at 2x. This
// is how the panel is checked against docs/minisonic2-panel-patch.png
// without loading it into a DAW.
//
//   tools/render-editor/build.sh [out-dir]
//
// writes editor.png (the default patch) and editor-drag.png (a cable in
// the hand, pulled from OSC1 OUT2 toward RING A).
//------------------------------------------------------------------------

#include "MinisonicController.h"
#include "MinisonicEditor.h"
#include "MinisonicPanel.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/coffscreencontext.h"
#include "vstgui/lib/events.h"
#include "vstgui/lib/platform/iplatformbitmap.h"
#include "vstgui/lib/platform/platformfactory.h"
#include "vstgui/lib/vstguiinit.h"

#include <CoreFoundation/CoreFoundation.h>

#include <cstdio>
#include <string>

using namespace VSTGUI;
using namespace Minisonic;

/** What vstguieditor.cpp expects of the module it is built into (moduleinit
    reads it). There is no module here, and main() initialises VSTGUI. */
void* moduleHandle = nullptr;

namespace {

bool render (CFrame* frame, const std::string& path)
{
	const CRect size = frame->getViewSize ();
	auto context = COffscreenContext::create (CPoint (size.getWidth (), size.getHeight ()), 2.0);
	if (!context)
	{
		std::fprintf (stderr, "no offscreen context\n");
		return false;
	}
	context->beginDraw ();
	frame->drawRect (context, size);
	context->endDraw ();

	auto bitmap = context->getBitmap ();
	if (!bitmap || !bitmap->getPlatformBitmap ())
		return false;
	const auto png = getPlatformFactory ().createBitmapMemoryPNGRepresentation (bitmap->getPlatformBitmap ());
	FILE* file = std::fopen (path.c_str (), "wb");
	if (!file)
		return false;
	std::fwrite (png.data (), 1, png.size (), file);
	std::fclose (file);
	std::printf ("%s  %d x %d (2x)\n", path.c_str (), (int) size.getWidth (), (int) size.getHeight ());
	return true;
}

template <typename T>
T* findView (CFrame* frame)
{
	for (uint32_t i = 0; i < frame->getNbViews (); ++i)
		if (auto* v = dynamic_cast<T*> (frame->getView (i)))
			return v;
	return nullptr;
}

} // anonymous namespace

int main (int argc, char** argv)
{
	const std::string out = (argc > 1) ? argv[1] : "docs";
	VSTGUI::init (CFBundleGetMainBundle ());

	auto* controller = new MinisonicController;
	controller->initialize (nullptr);
	controller->setParamNormalized (kEs1Live, 0.8);   // one lamp lit, for the picture
	controller->setParamNormalized (kExtInMeter, 0.5 * 0.708);   // the VU needle at -3 VU

	auto* editor = new MinisonicEditor (controller);
	controller->editorAttached (editor);
	auto* frame = new CFrame (CRect (0, 0, Layout::kEditorWidth, Layout::kEditorHeight), editor);
	editor->buildViews (frame);

	bool ok = render (frame, out + "/editor.png");

	if (auto* bay = findView<Panel::PatchBay> (frame))
	{
		double x, y;
		Layout::jackCentre (Layout::kGroups[1], 3, x, y);     // OSC1 OUT2
		MouseDownEvent down;
		down.mousePosition = CPoint (x, y);
		down.buttonState = MouseButton::Left;
		down.clickCount = 1;
		bay->onMouseDownEvent (down);
		double tx, ty;
		Layout::jackCentre (Layout::kGroups[4], 0, tx, ty);   // RING A
		MouseMoveEvent move;
		move.mousePosition = CPoint (tx + 2, ty + 1);
		bay->onMouseMoveEvent (move);
		ok = render (frame, out + "/editor-drag.png") && ok;
		MouseCancelEvent cancel;
		bay->onMouseCancelEvent (cancel);
	}

	// The About box, as a click on the wordmark opens it.
	editor->openAbout ();
	ok = render (frame, out + "/editor-about.png") && ok;
	editor->closeAbout ();

	// A preset chosen, then a knob moved: the "*" appears.
	controller->setParamNormalized (kProgram, presetNormalizedFromIndex (2));
	controller->setParamNormalized (kOsc1Freq, 0.3);
	ok = render (frame, out + "/editor-preset.png") && ok;

	controller->editorDestroyed (editor);
	frame->forget ();
	VSTGUI::exit ();
	return ok ? 0 : 1;
}
