#pragma once
#include "k2stdint.h"

// KOTOR 1 only. KOTOR 1 has no C++ GL layer: the engine calls the C imports `android_port_glX`, plus
// six bare OpenGL ES framebuffer entry points, directly. Each translation unit includes this header
// in place of its own `ASLgl` block. Each GL name below is a macro for the K1 import and `ASLgl` holds
// a using-declaration of it, so an `ASLgl::glX` call site is shared between the two engines and
// calls the import directly. A host build links KOTOR II's ASLgl layer as well, and the macros keep
// its `ASLgl::glX` definitions apart from these.

extern "C" {
void android_port_glActiveTexture(unsigned int);
void android_port_glActiveTextureARB(unsigned int);
void android_port_glAlphaFunc(unsigned int, float);
void android_port_glBegin(unsigned int);
void android_port_glBindBuffer(unsigned int, unsigned int);
void android_port_glBindProgramARB(unsigned int, unsigned int);
void android_port_glBindTexture(unsigned int, unsigned int);
void android_port_glBlendFunc(unsigned int, unsigned int);
void android_port_glBufferData(unsigned int, int64_t, const void*, unsigned int);
void android_port_glBufferSubData(unsigned int, int64_t, int64_t, const void*);
void android_port_glCallLists(int, unsigned int, const void*);
void android_port_glClear(unsigned int);
void android_port_glClearColor(float, float, float, float);
void android_port_glClearDepth(double);
void android_port_glClearStencil(int);
void android_port_glClientActiveTexture(unsigned int);
void android_port_glColor3f(float, float, float);
void android_port_glColor4f(float, float, float, float);
void android_port_glColor4fv(const float*);
void android_port_glColor4ubv(const unsigned char*);
void android_port_glColorMask(unsigned char, unsigned char, unsigned char, unsigned char);
void android_port_glColorPointer(int, unsigned int, int, const void*);
void android_port_glCompressedTexImage2D(unsigned int, int, unsigned int, int, int, int, int, const void*);
void android_port_glCompressedTexImage2DARB(unsigned int, int, unsigned int, int, int, int, int, const void*);
void android_port_glCopyTexImage2D(unsigned int, int, unsigned int, int, int, int, int, int);
void android_port_glCopyTexSubImage2D(unsigned int, int, int, int, int, int, int, int);
void android_port_glDeleteBuffers(int, const unsigned int*);
void android_port_glDeleteLists(unsigned int, int);
void android_port_glDeleteProgramsARB(int, const unsigned int*);
void android_port_glDeleteTextures(int, const unsigned int*);
void android_port_glDepthFunc(unsigned int);
void android_port_glDepthMask(unsigned char);
void android_port_glDisable(unsigned int);
void android_port_glDisableClientState(unsigned int);
void android_port_glDisableVertexAttribArrayARB(unsigned int);
void android_port_glDrawArrays(unsigned int, int, int);
void android_port_glDrawElements(unsigned int, int, unsigned int, const void*);
void android_port_glEnable(unsigned int);
void android_port_glEnableClientState(unsigned int);
void android_port_glEnableVertexAttribArrayARB(unsigned int);
void android_port_glEnd();
void android_port_glFlush();
void android_port_glFogf(unsigned int, float);
void android_port_glFogfv(unsigned int, const float*);
void android_port_glFogi(unsigned int, int);
void android_port_glFrontFace(unsigned int);
void android_port_glGenBuffers(int, unsigned int*);
void android_port_glGenProgramsARB(int, unsigned int*);
void android_port_glGenTextures(int, unsigned int*);
void android_port_glGetBufferParameteriv(unsigned int, unsigned int, int*);
unsigned int android_port_glGetError();
void android_port_glGetFloatv(unsigned int, float*);
void android_port_glGetIntegerv(unsigned int, int*);
const unsigned char* android_port_glGetString(unsigned int);
void android_port_glGetTexParameteriv(unsigned int, unsigned int, int*);
unsigned char android_port_glIsEnabled(unsigned int);
unsigned char android_port_glIsTexture(unsigned int);
void android_port_glLightModelfv(unsigned int, const float*);
void android_port_glLightfv(unsigned int, unsigned int, const float*);
void android_port_glLineWidth(float);
void android_port_glListBase(unsigned int);
void android_port_glLoadIdentity();
void android_port_glMaterialfv(unsigned int, unsigned int, const float*);
void android_port_glMatrixMode(unsigned int);
void android_port_glMultMatrixf(const float*);
void android_port_glNormal3f(float, float, float);
void android_port_glNormal3fv(const float*);
void android_port_glNormalPointer(unsigned int, int, const void*);
void android_port_glOrtho(double, double, double, double, double, double);
void android_port_glPointSize(float);
void android_port_glPolygonMode(unsigned int, unsigned int);
void android_port_glPopAttrib();
void android_port_glPopClientAttrib();
void android_port_glPopMatrix();
void android_port_glProgramEnvParameter4fARB(unsigned int, unsigned int, float, float, float, float);
void android_port_glProgramEnvParameter4fvARB(unsigned int, unsigned int, const float*);
void android_port_glProgramStringARB(unsigned int, unsigned int, int, const void*);
void android_port_glPushAttrib(unsigned int);
void android_port_glPushClientAttrib(unsigned int);
void android_port_glPushMatrix();
void android_port_glRasterPos2f(float, float);
void android_port_glReadPixels(int, int, int, int, unsigned int, unsigned int, void*);
void android_port_glRotatef(float, float, float, float);
void android_port_glScalef(float, float, float);
void android_port_glScissor(int, int, int, int);
void android_port_glStencilFunc(unsigned int, int, unsigned int);
void android_port_glStencilMask(unsigned int);
void android_port_glStencilOp(unsigned int, unsigned int, unsigned int);
void android_port_glTexCoord2f(float, float);
void android_port_glTexCoordPointer(int, unsigned int, int, const void*);
void android_port_glTexEnvi(unsigned int, unsigned int, int);
void android_port_glTexGeni(unsigned int, unsigned int, int);
void android_port_glTexImage2D(unsigned int, int, int, int, int, int, unsigned int, unsigned int, const void*);
void android_port_glTexParameterf(unsigned int, unsigned int, float);
void android_port_glTexParameteri(unsigned int, unsigned int, int);
void android_port_glTexSubImage2D(unsigned int, int, int, int, int, int, unsigned int, unsigned int, const void*);
void android_port_glTranslatef(float, float, float);
void android_port_glVertex2f(float, float);
void android_port_glVertex3f(float, float, float);
void android_port_glVertex3fv(const float*);
void android_port_glVertex4f(float, float, float, float);
void android_port_glVertexAttribPointerARB(unsigned int, int, unsigned int, unsigned char, int, const void*);
void android_port_glVertexPointer(int, unsigned int, int, const void*);
void android_port_glViewport(int, int, int, int);
void android_port_glViewportRaw(int, int, int, int);

// the bare OpenGL ES framebuffer imports
void glBindRenderbuffer(unsigned int, unsigned int);
unsigned int glCheckFramebufferStatus(unsigned int);
void glFramebufferRenderbuffer(unsigned int, unsigned int, unsigned int, unsigned int);
void glGenFramebuffers(int, unsigned int*);
void glGenRenderbuffers(int, unsigned int*);
void glRenderbufferStorage(unsigned int, unsigned int, int, int);

// the OES framebuffer twins, used by every other K1 framebuffer site
void glBindFramebufferOES(unsigned int, unsigned int);
void glBindRenderbufferOES(unsigned int, unsigned int);
unsigned int glCheckFramebufferStatusOES(unsigned int);
void glFramebufferRenderbufferOES(unsigned int, unsigned int, unsigned int, unsigned int);
void glFramebufferTexture2DOES(unsigned int, unsigned int, unsigned int, unsigned int, int);
void glGenFramebuffersOES(int, unsigned int*);
void glGenRenderbuffersOES(int, unsigned int*);
void glRenderbufferStorageOES(unsigned int, unsigned int, int, int);
}

#define glActiveTexture android_port_glActiveTexture
#define glAlphaFunc android_port_glAlphaFunc
#define glBegin android_port_glBegin
#define glBindProgramARB android_port_glBindProgramARB
#define glBindTexture android_port_glBindTexture
#define glBlendFunc android_port_glBlendFunc
#define glCallLists android_port_glCallLists
#define glClear android_port_glClear
#define glClearColor android_port_glClearColor
#define glClearDepth android_port_glClearDepth
#define glClearStencil android_port_glClearStencil
#define glColor3f android_port_glColor3f
#define glColor4f android_port_glColor4f
#define glColor4fv android_port_glColor4fv
#define glColor4ubv android_port_glColor4ubv
#define glColorMask android_port_glColorMask
#define glColorPointer android_port_glColorPointer
#define glCopyTexImage2D android_port_glCopyTexImage2D
#define glCopyTexSubImage2D android_port_glCopyTexSubImage2D
#define glDeleteLists android_port_glDeleteLists
#define glDeleteProgramsARB android_port_glDeleteProgramsARB
#define glDeleteTextures android_port_glDeleteTextures
#define glDepthFunc android_port_glDepthFunc
#define glDepthMask android_port_glDepthMask
#define glDisable android_port_glDisable
#define glDisableClientState android_port_glDisableClientState
#define glDisableVertexAttribArrayARB android_port_glDisableVertexAttribArrayARB
#define glDrawArrays android_port_glDrawArrays
#define glDrawElements android_port_glDrawElements
#define glEnable android_port_glEnable
#define glEnableClientState android_port_glEnableClientState
#define glEnableVertexAttribArrayARB android_port_glEnableVertexAttribArrayARB
#define glEnd android_port_glEnd
#define glFlush android_port_glFlush
#define glFogf android_port_glFogf
#define glFogfv android_port_glFogfv
#define glFogi android_port_glFogi
#define glFrontFace android_port_glFrontFace
#define glGenProgramsARB android_port_glGenProgramsARB
#define glGenTextures android_port_glGenTextures
#define glGetError android_port_glGetError
#define glGetFloatv android_port_glGetFloatv
#define glGetIntegerv android_port_glGetIntegerv
#define glGetString android_port_glGetString
#define glGetTexParameteriv android_port_glGetTexParameteriv
#define glIsEnabled android_port_glIsEnabled
#define glIsTexture android_port_glIsTexture
#define glLightModelfv android_port_glLightModelfv
#define glLightfv android_port_glLightfv
#define glLineWidth android_port_glLineWidth
#define glListBase android_port_glListBase
#define glLoadIdentity android_port_glLoadIdentity
#define glMaterialfv android_port_glMaterialfv
#define glMatrixMode android_port_glMatrixMode
#define glMultMatrixf android_port_glMultMatrixf
#define glNormal3f android_port_glNormal3f
#define glNormal3fv android_port_glNormal3fv
#define glNormalPointer android_port_glNormalPointer
#define glOrtho android_port_glOrtho
#define glPointSize android_port_glPointSize
#define glPolygonMode android_port_glPolygonMode
#define glPopAttrib android_port_glPopAttrib
#define glPopClientAttrib android_port_glPopClientAttrib
#define glPopMatrix android_port_glPopMatrix
#define glProgramEnvParameter4fARB android_port_glProgramEnvParameter4fARB
#define glProgramEnvParameter4fvARB android_port_glProgramEnvParameter4fvARB
#define glProgramStringARB android_port_glProgramStringARB
#define glPushAttrib android_port_glPushAttrib
#define glPushClientAttrib android_port_glPushClientAttrib
#define glPushMatrix android_port_glPushMatrix
#define glRasterPos2f android_port_glRasterPos2f
#define glReadPixels android_port_glReadPixels
#define glRotatef android_port_glRotatef
#define glScalef android_port_glScalef
#define glScissor android_port_glScissor
#define glStencilFunc android_port_glStencilFunc
#define glStencilMask android_port_glStencilMask
#define glStencilOp android_port_glStencilOp
#define glTexCoord2f android_port_glTexCoord2f
#define glTexCoordPointer android_port_glTexCoordPointer
#define glTexEnvi android_port_glTexEnvi
#define glTexGeni android_port_glTexGeni
#define glTexImage2D android_port_glTexImage2D
#define glTexParameterf android_port_glTexParameterf
#define glTexParameteri android_port_glTexParameteri
#define glTexSubImage2D android_port_glTexSubImage2D
#define glTranslatef android_port_glTranslatef
#define glVertex2f android_port_glVertex2f
#define glVertex3f android_port_glVertex3f
#define glVertex3fv android_port_glVertex3fv
#define glVertex4f android_port_glVertex4f
#define glVertexAttribPointerARB android_port_glVertexAttribPointerARB
#define glVertexPointer android_port_glVertexPointer
#define glViewport android_port_glViewport

// K1 drops the ARB suffix
#define glActiveTextureARB android_port_glActiveTexture
#define glBindBufferARB android_port_glBindBuffer
#define glBufferDataARB android_port_glBufferData
#define glBufferSubDataARB android_port_glBufferSubData
#define glClientActiveTextureARB android_port_glClientActiveTexture
#define glCompressedTexImage2DARB android_port_glCompressedTexImage2D
#define glDeleteBuffersARB android_port_glDeleteBuffers
#define glGenBuffersARB android_port_glGenBuffers
#define glGetBufferParameterivARB android_port_glGetBufferParameteriv

namespace ASLgl {
using ::android_port_glActiveTexture;
using ::android_port_glAlphaFunc;
using ::android_port_glBegin;
using ::android_port_glBindProgramARB;
using ::android_port_glBindTexture;
using ::android_port_glBlendFunc;
using ::android_port_glCallLists;
using ::android_port_glClear;
using ::android_port_glClearColor;
using ::android_port_glClearDepth;
using ::android_port_glClearStencil;
using ::android_port_glColor3f;
using ::android_port_glColor4f;
using ::android_port_glColor4fv;
using ::android_port_glColor4ubv;
using ::android_port_glColorMask;
using ::android_port_glColorPointer;
using ::android_port_glCopyTexImage2D;
using ::android_port_glCopyTexSubImage2D;
using ::android_port_glDeleteLists;
using ::android_port_glDeleteProgramsARB;
using ::android_port_glDeleteTextures;
using ::android_port_glDepthFunc;
using ::android_port_glDepthMask;
using ::android_port_glDisable;
using ::android_port_glDisableClientState;
using ::android_port_glDisableVertexAttribArrayARB;
using ::android_port_glDrawArrays;
using ::android_port_glDrawElements;
using ::android_port_glEnable;
using ::android_port_glEnableClientState;
using ::android_port_glEnableVertexAttribArrayARB;
using ::android_port_glEnd;
using ::android_port_glFlush;
using ::android_port_glFogf;
using ::android_port_glFogfv;
using ::android_port_glFogi;
using ::android_port_glFrontFace;
using ::android_port_glGenProgramsARB;
using ::android_port_glGenTextures;
using ::android_port_glGetError;
using ::android_port_glGetFloatv;
using ::android_port_glGetIntegerv;
using ::android_port_glGetString;
using ::android_port_glGetTexParameteriv;
using ::android_port_glIsEnabled;
using ::android_port_glIsTexture;
using ::android_port_glLightModelfv;
using ::android_port_glLightfv;
using ::android_port_glLineWidth;
using ::android_port_glListBase;
using ::android_port_glLoadIdentity;
using ::android_port_glMaterialfv;
using ::android_port_glMatrixMode;
using ::android_port_glMultMatrixf;
using ::android_port_glNormal3f;
using ::android_port_glNormal3fv;
using ::android_port_glNormalPointer;
using ::android_port_glOrtho;
using ::android_port_glPointSize;
using ::android_port_glPolygonMode;
using ::android_port_glPopAttrib;
using ::android_port_glPopClientAttrib;
using ::android_port_glPopMatrix;
using ::android_port_glProgramEnvParameter4fARB;
using ::android_port_glProgramEnvParameter4fvARB;
using ::android_port_glProgramStringARB;
using ::android_port_glPushAttrib;
using ::android_port_glPushClientAttrib;
using ::android_port_glPushMatrix;
using ::android_port_glRasterPos2f;
using ::android_port_glReadPixels;
using ::android_port_glRotatef;
using ::android_port_glScalef;
using ::android_port_glScissor;
using ::android_port_glStencilFunc;
using ::android_port_glStencilMask;
using ::android_port_glStencilOp;
using ::android_port_glTexCoord2f;
using ::android_port_glTexCoordPointer;
using ::android_port_glTexEnvi;
using ::android_port_glTexGeni;
using ::android_port_glTexImage2D;
using ::android_port_glTexParameterf;
using ::android_port_glTexParameteri;
using ::android_port_glTexSubImage2D;
using ::android_port_glTranslatef;
using ::android_port_glVertex2f;
using ::android_port_glVertex3f;
using ::android_port_glVertex3fv;
using ::android_port_glVertex4f;
using ::android_port_glVertexAttribPointerARB;
using ::android_port_glVertexPointer;
using ::android_port_glViewport;

using ::android_port_glBindBuffer;
using ::android_port_glBufferData;
using ::android_port_glBufferSubData;
using ::android_port_glClientActiveTexture;
using ::android_port_glCompressedTexImage2D;
using ::android_port_glDeleteBuffers;
using ::android_port_glGenBuffers;
using ::android_port_glGetBufferParameteriv;

// the bare OpenGL ES framebuffer imports
using ::glBindRenderbuffer;
using ::glCheckFramebufferStatus;
using ::glFramebufferRenderbuffer;
using ::glGenFramebuffers;
using ::glGenRenderbuffers;
using ::glRenderbufferStorage;

// no K1 import: K1 never makes these calls, so they stay as K2 externs
void glActiveStencilFaceEXT(unsigned int);
void glBitmap(int, int, float, float, float, float, const unsigned char*);
void glColorMaterial(unsigned int, unsigned int);
void glDeleteRenderbuffersEXT(int, const unsigned int*);
void glDrawBuffer(unsigned int);
void glEndList();
unsigned int glGenLists(int);
unsigned char glIsProgramARB(unsigned int);
void glMultiTexCoord2fARB(unsigned int, float, float);
void glMultiTexCoord3fARB(unsigned int, float, float, float);
void glNewList(unsigned int, unsigned int);
void glPixelStorei(unsigned int, int);
void glPolygonOffset(float, float);
void glTexImage1D(unsigned int, int, int, int, int, unsigned int, unsigned int, const void*);
void glTexImage3D(unsigned int, int, int, int, int, int, int, unsigned int, unsigned int, const void*);
void glTexSubImage3D(unsigned int, int, int, int, int, int, int, int, unsigned int, unsigned int, const void*);
}
