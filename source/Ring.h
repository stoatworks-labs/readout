#pragma once

#include <FFGLSDK.h>

//kMaxSlots, the deepest the ring goes, lives in Sensor.h: the OpenFX build
//has no ring, but it bounds its temporal window by the same number.
#include "Sensor.h"

namespace readout
{
/**
	The last N input frames, as the layers of one array texture.

	The readout pass needs every recent frame at once: a single row's exposure
	window can straddle two or three of them, and the whole picture spans up
	to (readout + exposure) worth. Sixteen separate textures would be sixteen
	sampler bindings, and GLSL 4.10 indexes a sampler array only with a
	dynamically uniform expression -- which a per-pixel frame age is not. One
	`GL_TEXTURE_2D_ARRAY` with a layer per slot is a single sampler that any
	integer can index, so the shader can walk the window per pixel.

	The frame of age k is at layer `( head - k + slots ) % slots`, and the pass
	that captures the input draws into layer `head` through an FBO whose
	colour attachment is re-pointed at that layer each frame.

	Three lessons from the fleet's PassBuffer carried over: reallocate only
	when the shape changes (`Ensure` runs every frame and is a no-op in nearly
	all of them), clear on allocation (a slot is shown to the operator for as
	long as it is in the window, so undefined texture memory would sit on the
	programme feed rather than flicker for a frame), and free the texture
	yourself -- there is no SDK object underneath this one to forget to.

	A new DEPTH at the same picture size keeps the history: the newest frames
	are copied across, oldest first, and `head` and `filled` are rewritten to
	match. Before, a reshape emptied the ring, and the depth follows the
	measured frame period -- so a window sitting on a four-slot boundary (60 ms
	+ 40 ms is exactly 6 frames at 60 fps) emptied it every time host jitter
	nudged the period across, and the skew collapsed to the newest frame for
	the frames after. A new picture SIZE still empties it: those frames are of
	a different picture.
*/
class Ring
{
public:
	~Ring();

	/// Allocate at this size and depth, reusing the existing texture if it
	/// already matches. Returns false when the driver would not give us the
	/// memory.
	///
	/// `head` and `filled` are the caller's ring state, and a reshape rewrites
	/// them. The layer indexing is modulo the depth, so the layers cannot
	/// simply be kept: at the same size the newest min( filled, slots ) frames
	/// are copied into the new texture in age order; at a new size the ring
	/// starts empty. Either way the host's framebuffer bindings, viewport and
	/// clear colour are as they were when this returns.
	bool Ensure( GLsizei width, GLsizei height, int slots, int& head, int& filled );

	/// Bind the FBO to draw into the slot the newest frame belongs in, and
	/// set the viewport to the ring's size. Pair with `EndCapture`.
	void BeginCapture( int layer );
	void EndCapture();

	GLuint TextureID() const
	{
		return textureID;
	}

	GLsizei Width() const
	{
		return width;
	}

	GLsizei Height() const
	{
		return height;
	}

	int Slots() const
	{
		return slots;
	}

	/// True when the last `Ensure` reallocated the ring (and so rewrote the
	/// caller's head and fill count). Cleared by the next `Ensure`.
	bool WasReshaped() const
	{
		return reshaped;
	}

	void Destroy();

private:
	GLuint textureID = 0;
	GLuint fboID     = 0;
	GLsizei width    = 0;
	GLsizei height   = 0;
	int slots        = 0;
	bool reshaped    = false;
	GLint savedFBO   = 0;
};

} // namespace readout
