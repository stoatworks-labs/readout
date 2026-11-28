#include "Ring.h"

#include <algorithm>

namespace readout
{
Ring::~Ring()
{
	//Nothing GL can be done here -- a destructor may well run without a current
	//context. DeInitGL is where the release happens; this is only a reminder
	//that it has to.
}

namespace
{
/// One array texture of `slots` RGBA8 layers, bilinear and clamped. 0 when
/// the driver would not give us the memory.
GLuint allocateLayers( GLsizei width, GLsizei height, int slots )
{
	GLuint texture = 0;
	glGenTextures( 1, &texture );
	glBindTexture( GL_TEXTURE_2D_ARRAY, texture );
	glTexImage3D( GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, width, height, slots, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr );

	//Bilinear, because every fetch the readout pass makes is between texels:
	//the shake moves the sample point by a fraction of a pixel, and a sensor
	//row lands between two frames of the ring far more often than on one.
	glTexParameteri( GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
	//Clamp rather than repeat, although the shader never relies on it: a
	//fetch outside the picture returns nothing rather than the far edge, and
	//the clamp only decides what the bilinear footprint of the last texel
	//row sees.
	glTexParameteri( GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
	glTexParameteri( GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
	glBindTexture( GL_TEXTURE_2D_ARRAY, 0 );

	//The driver reports an allocation it could not honour here, or not at all.
	if( glGetError() != GL_NO_ERROR )
	{
		glDeleteTextures( 1, &texture );
		return 0;
	}
	return texture;
}
} // namespace

bool Ring::Ensure( GLsizei requestedWidth, GLsizei requestedHeight, int requestedSlots, int& head, int& filled )
{
	reshaped = false;

	if( requestedWidth <= 0 || requestedHeight <= 0 )
		return false;

	requestedSlots = std::clamp( requestedSlots, 2, kMaxSlots );

	if( textureID != 0 && width == requestedWidth && height == requestedHeight && slots == requestedSlots )
		return true;

	//Same picture, new depth: the frames already held are still the right
	//frames, so they come across. The old texture is kept until they have.
	const bool sameSize = textureID != 0 && width == requestedWidth && height == requestedHeight;
	int kept            = sameSize ? std::clamp( filled, 0, std::min( slots, requestedSlots ) ) : 0;

	GLuint layers = allocateLayers( requestedWidth, requestedHeight, requestedSlots );
	if( layers == 0 && textureID != 0 )
	{
		//Both at once did not fit. Give the old one back and start empty,
		//which is what every reshape used to do.
		Destroy();
		kept   = 0;
		layers = allocateLayers( requestedWidth, requestedHeight, requestedSlots );
	}
	if( layers == 0 )
	{
		Destroy();
		head   = 0;
		filled = 0;
		return false;
	}

	//Everything the host might have set that the copy and the clear touch.
	//The host's GL_FRAMEBUFFER is a read AND a draw binding, and they can
	//differ, so they are restored apart.
	GLint previousRead          = 0;
	GLint previousDraw          = 0;
	GLint previousViewport[ 4 ] = { 0, 0, 0, 0 };
	GLfloat previousClear[ 4 ]  = { 0.0f, 0.0f, 0.0f, 0.0f };
	glGetIntegerv( GL_READ_FRAMEBUFFER_BINDING, &previousRead );
	glGetIntegerv( GL_DRAW_FRAMEBUFFER_BINDING, &previousDraw );
	glGetIntegerv( GL_VIEWPORT, previousViewport );
	glGetFloatv( GL_COLOR_CLEAR_VALUE, previousClear );

	if( fboID == 0 )
		glGenFramebuffers( 1, &fboID );
	GLuint readFBO = 0;
	if( kept > 0 )
		glGenFramebuffers( 1, &readFBO );

	glBindFramebuffer( GL_FRAMEBUFFER, fboID );
	glViewport( 0, 0, requestedWidth, requestedHeight );
	glClearColor( 0.0f, 0.0f, 0.0f, 0.0f );

	//New layer L holds age kept - 1 - L: the oldest kept frame in layer 0 and
	//the newest in layer kept - 1, which becomes the head. Every other layer
	//is cleared. A buffer whose contents are undefined is not "a bit of noise
	//on the first frame", it is whatever texture memory the driver handed
	//back -- and a slot is shown for as many frames as the window is long.
	bool complete = true;
	for( int layer = 0; layer < requestedSlots; ++layer )
	{
		glFramebufferTextureLayer( GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, layers, 0, layer );
		if( glCheckFramebufferStatus( GL_DRAW_FRAMEBUFFER ) != GL_FRAMEBUFFER_COMPLETE )
		{
			complete = false;
			break;
		}

		const int age = kept - 1 - layer;
		if( age >= 0 )
		{
			const int from = ( head - age + slots * 2 ) % slots;
			glBindFramebuffer( GL_READ_FRAMEBUFFER, readFBO );
			glFramebufferTextureLayer( GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, textureID, 0, from );
			glBlitFramebuffer( 0, 0, requestedWidth, requestedHeight, 0, 0, requestedWidth, requestedHeight,
			                   GL_COLOR_BUFFER_BIT, GL_NEAREST );
		}
		else
		{
			glClear( GL_COLOR_BUFFER_BIT );
		}
	}

	glBindFramebuffer( GL_READ_FRAMEBUFFER, static_cast< GLuint >( previousRead ) );
	glBindFramebuffer( GL_DRAW_FRAMEBUFFER, static_cast< GLuint >( previousDraw ) );
	glViewport( previousViewport[ 0 ], previousViewport[ 1 ], previousViewport[ 2 ], previousViewport[ 3 ] );
	glClearColor( previousClear[ 0 ], previousClear[ 1 ], previousClear[ 2 ], previousClear[ 3 ] );

	if( readFBO != 0 )
		glDeleteFramebuffers( 1, &readFBO );
	if( textureID != 0 )
		glDeleteTextures( 1, &textureID );
	textureID = layers;

	if( !complete )
	{
		Destroy();
		head   = 0;
		filled = 0;
		return false;
	}

	width    = requestedWidth;
	height   = requestedHeight;
	slots    = requestedSlots;
	head     = kept > 0 ? kept - 1 : 0;
	filled   = kept;
	reshaped = true;
	return true;
}

void Ring::BeginCapture( int layer )
{
	glGetIntegerv( GL_FRAMEBUFFER_BINDING, &savedFBO );
	glBindFramebuffer( GL_FRAMEBUFFER, fboID );
	glFramebufferTextureLayer( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, textureID, 0,
	                           std::clamp( layer, 0, std::max( 0, slots - 1 ) ) );
	glViewport( 0, 0, width, height );
}

void Ring::EndCapture()
{
	//The framebuffer is put back; the viewport deliberately is not, because
	//nothing here knows what the host's was. The plugin captures the host
	//viewport before the first pass and restores it before the last, the way
	//every effect in the fleet has to.
	glBindFramebuffer( GL_FRAMEBUFFER, static_cast< GLuint >( savedFBO ) );
}

void Ring::Destroy()
{
	if( fboID != 0 )
	{
		glDeleteFramebuffers( 1, &fboID );
		fboID = 0;
	}
	if( textureID != 0 )
	{
		glDeleteTextures( 1, &textureID );
		textureID = 0;
	}
	width  = 0;
	height = 0;
	slots  = 0;
}

} // namespace readout
