/* ------------------------------------------------------------
name: "Violine"
Code generated with Faust 2.88.0 (https://faust.grame.fr)
Compilation options: -a C:/Projekte/PhysModSynth/dsp/faust_arch.h -lang cpp -i -fpga-mem-th 4 -ct 1 -cn FaustViolin -es 1 -mcd 16 -mdd 1024 -mdy 33 -single -ftz 0
------------------------------------------------------------ */

#ifndef  __FaustViolin_H__
#define  __FaustViolin_H__

// Minimale Faust-Architekturdatei: nur die DSP-Klasse, kein Audio-/GUI-Treiber.
// JUCE uebernimmt alles andere (siehe source/dsp/FaustResonator.h).
/************************** BEGIN dsp.h ********************************
 FAUST Architecture File
 Copyright (C) 2003-2022 GRAME, Centre National de Creation Musicale
 ---------------------------------------------------------------------
 This program is free software; you can redistribute it and/or modify
 it under the terms of the GNU Lesser General Public License as published by
 the Free Software Foundation; either version 2.1 of the License, or
 (at your option) any later version.
 
 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 GNU Lesser General Public License for more details.
 
 You should have received a copy of the GNU Lesser General Public License
 along with this program; if not, write to the Free Software
 Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 
 EXCEPTION : As a special exception, you may create a larger work
 that contains this FAUST architecture section and distribute
 that work under terms of your choice, so long as this FAUST
 architecture section is not modified.
 ************************************************************************/

#ifndef __dsp__
#define __dsp__

#include <string>
#include <vector>
#include <cstdint>

/************************************************************************
 FAUST Architecture File
 Copyright (C) 2003-2022 GRAME, Centre National de Creation Musicale
 ---------------------------------------------------------------------
 This program is free software; you can redistribute it and/or modify
 it under the terms of the GNU Lesser General Public License as published by
 the Free Software Foundation; either version 2.1 of the License, or
 (at your option) any later version.
 
 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 GNU Lesser General Public License for more details.
 
 You should have received a copy of the GNU Lesser General Public License
 along with this program; if not, write to the Free Software
 Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 
 EXCEPTION : As a special exception, you may create a larger work
 that contains this FAUST architecture section and distribute
 that work under terms of your choice, so long as this FAUST
 architecture section is not modified.
 ***************************************************************************/

#ifndef __export__
#define __export__

// Version as a global string
#define FAUSTVERSION "2.88.0"

// Version as separated [major,minor,patch] values
#define FAUSTMAJORVERSION 2
#define FAUSTMINORVERSION 88
#define FAUSTPATCHVERSION 0

// Use FAUST_API for code that is part of the external API but is also compiled in faust and libfaust
// Use LIBFAUST_API for code that is compiled in faust and libfaust

#ifdef _WIN32
    #pragma warning (disable: 4251)
    #ifdef FAUST_EXE
        #define FAUST_API
        #define LIBFAUST_API
    #elif FAUST_LIB
        #define FAUST_API __declspec(dllexport)
        #define LIBFAUST_API __declspec(dllexport)
    #else
        #define FAUST_API
        #define LIBFAUST_API 
    #endif
#else
    #ifdef FAUST_EXE
        #define FAUST_API
        #define LIBFAUST_API
    #else
        #define FAUST_API __attribute__((visibility("default")))
        #define LIBFAUST_API __attribute__((visibility("default")))
    #endif
#endif

#endif

#ifndef FAUSTFLOAT
#define FAUSTFLOAT float
#endif

struct FAUST_API UI;
struct FAUST_API Meta;

/**
 * DSP memory manager.
 */

struct FAUST_API dsp_memory_manager {
    
    enum MemType { kInt32, kInt32_ptr, kFloat, kFloat_ptr, kDouble, kDouble_ptr, kQuad, kQuad_ptr, kFixedPoint, kFixedPoint_ptr, kObj, kObj_ptr, kSound, kSound_ptr };

    virtual ~dsp_memory_manager() = default;
    
    /**
     * Inform the Memory Manager with the number of expected memory zones.
     * @param count - the number of expected memory zones
     */
    virtual void begin(size_t count) {}
    
    /**
     * Give the Memory Manager information on a given memory zone.
     * @param name - the memory zone name
     * @param type - the memory zone type (in MemType)
     * @param size - the size in unit of the memory type of the memory zone
     * @param size_bytes - the size in bytes of the memory zone
     * @param reads - the number of Read access to the zone used to compute one frame
     * @param writes - the number of Write access to the zone used to compute one frame
     */
    virtual void info(const char* name, MemType type, size_t size, size_t size_bytes, size_t reads, size_t writes) {}
  
    /**
     * Inform the Memory Manager that all memory zones have been described,
     * to possibly start a 'compute the best allocation strategy' step.
     */
    virtual void end() {}
    
    /**
     * Allocate a memory zone.
     * @param size - the memory zone size in bytes
     */
    virtual void* allocate(size_t size) = 0;
    
    /**
     * Destroy a memory zone.
     * @param ptr - the memory zone pointer to be deallocated
     */
    virtual void destroy(void* ptr) = 0;
    
};

/**
* Signal processor definition.
*/

class FAUST_API dsp {

    public:

        dsp() = default;
        virtual ~dsp() = default;

        /* Return instance number of audio inputs */
        virtual int getNumInputs() = 0;
    
        /* Return instance number of audio outputs */
        virtual int getNumOutputs() = 0;
    
        /**
         * Trigger the ui_interface parameter with instance specific calls
         * to 'openTabBox', 'addButton', 'addVerticalSlider'... in order to build the UI.
         *
         * @param ui_interface - the user interface builder
         */
        virtual void buildUserInterface(UI* ui_interface) = 0;
    
        /* Return the sample rate currently used by the instance */
        virtual int getSampleRate() = 0;
    
        /**
         * Global init, calls the following methods:
         * - static class 'classInit': static tables initialization
         * - 'instanceInit': constants and instance state initialization
         *
         * @param sample_rate - the sampling rate in Hz
         */
        virtual void init(int sample_rate) = 0;

        /**
         * Init instance state.
         *
         * @param sample_rate - the sampling rate in Hz
         */
        virtual void instanceInit(int sample_rate) = 0;
    
        /**
         * Init instance constant state.
         *
         * @param sample_rate - the sampling rate in Hz
         */
        virtual void instanceConstants(int sample_rate) = 0;
    
        /* Init default control parameters values */
        virtual void instanceResetUserInterface() = 0;
    
        /* Init instance state (like delay lines...) but keep the control parameter values */
        virtual void instanceClear() = 0;
 
        /**
         * Return a clone of the instance.
         *
         * @return a copy of the instance on success, otherwise a null pointer.
         */
        virtual ::dsp* clone() = 0;
    
        /**
         * Trigger the Meta* m parameter with instance specific calls to 'declare' (key, value) metadata.
         *
         * @param m - the Meta* meta user
         */
        virtual void metadata(Meta* m) = 0;

    
        /**
         * Read all controllers (buttons, sliders, etc.), and update the DSP state to be used by 'frame' or 'compute'.
         * This method will be filled with the -ec (--external-control) option.
         */
        virtual void control() {}
    
        /**
         * DSP instance computation to process one single frame.
         *
         * Note that by default inputs and outputs buffers are supposed to be distinct memory zones,
         * so one cannot safely write frame(inputs, inputs).
         * The -inpl option can be used for that, but only in scalar mode for now.
         * This method will be filled with the -os (--one-sample) option.
         *
         * @param inputs - the input audio buffers as an array of FAUSTFLOAT samples (eiher float, double or quad)
         * @param outputs - the output audio buffers as an array of FAUSTFLOAT samples (eiher float, double or quad)
         */
        virtual void frame(FAUSTFLOAT* inputs, FAUSTFLOAT* outputs) {}
        
        /**
         * DSP instance computation to be called with successive in/out audio buffers.
         *
         * Note that by default inputs and outputs buffers are supposed to be distinct memory zones,
         * so one cannot safely write compute(count, inputs, inputs).
         * The -inpl compilation option can be used for that, but only in scalar mode for now.
         *
         * @param count - the number of frames to compute
         * @param inputs - the input audio buffers as an array of non-interleaved FAUSTFLOAT buffers
         * (containing either float, double or quad samples)
         * @param outputs - the output audio buffers as an array of non-interleaved FAUSTFLOAT buffers
         * (containing either float, double or quad samples)
         */
        virtual void compute(int count, FAUSTFLOAT** inputs, FAUSTFLOAT** outputs) = 0;
    
        /**
         * Alternative DSP instance computation method for use by subclasses, incorporating an additional `date_usec` parameter,
         * which specifies the timestamp of the first sample in the audio buffers.
         *
         * @param date_usec - the timestamp in microsec given by audio driver. By convention timestamp of -1 means 'no timestamp conversion',
         * events already have a timestamp expressed in frames.
         * @param count - the number of frames to compute
         * @param inputs - the input audio buffers as an array of non-interleaved FAUSTFLOAT samples (either float, double or quad)
         * @param outputs - the output audio buffers as an array of non-interleaved FAUSTFLOAT samples (either float, double or quad)
         */
        virtual void compute(double /*date_usec*/, int count, FAUSTFLOAT** inputs, FAUSTFLOAT** outputs) { compute(count, inputs, outputs); }
       
};

/**
 * Generic DSP decorator.
 */

class FAUST_API decorator_dsp : public ::dsp {

    protected:

        ::dsp* fDSP;

    public:

        decorator_dsp(::dsp* dsp = nullptr):fDSP(dsp) {}
        virtual ~decorator_dsp() { delete fDSP; }

        virtual int getNumInputs() override { return fDSP->getNumInputs(); }
        virtual int getNumOutputs() override { return fDSP->getNumOutputs(); }
        virtual void buildUserInterface(UI* ui_interface) override { fDSP->buildUserInterface(ui_interface); }
        virtual int getSampleRate() override { return fDSP->getSampleRate(); }
        virtual void init(int sample_rate) override { fDSP->init(sample_rate); }
        virtual void instanceInit(int sample_rate) override { fDSP->instanceInit(sample_rate); }
        virtual void instanceConstants(int sample_rate) override { fDSP->instanceConstants(sample_rate); }
        virtual void instanceResetUserInterface() override { fDSP->instanceResetUserInterface(); }
        virtual void instanceClear() override { fDSP->instanceClear(); }
        virtual decorator_dsp* clone() override { return new decorator_dsp(fDSP->clone()); }
        virtual void metadata(Meta* m) override { fDSP->metadata(m); }
        // Beware: subclasses usually have to overload the two 'compute' methods
        virtual void control() override { fDSP->control(); }
        virtual void frame(FAUSTFLOAT* inputs, FAUSTFLOAT* outputs) override { fDSP->frame(inputs, outputs); }
        virtual void compute(int count, FAUSTFLOAT** inputs, FAUSTFLOAT** outputs) override { fDSP->compute(count, inputs, outputs); }
        virtual void compute(double date_usec, int count, FAUSTFLOAT** inputs, FAUSTFLOAT** outputs) override { fDSP->compute(date_usec, count, inputs, outputs); }
    
};

/**
 * DSP factory class, used with LLVM and Interpreter backends
 * to create DSP instances from a compiled DSP program.
 */

class FAUST_API dsp_factory {
    
    protected:
    
        // So that to force sub-classes to use deleteDSPFactory(dsp_factory* factory);
        virtual ~dsp_factory() = default;
    
    public:
    
        /* Return factory name */
        virtual std::string getName() = 0;
    
        /* Return factory SHA key */
        virtual std::string getSHAKey() = 0;
    
        /* Return factory expanded DSP code */
        virtual std::string getDSPCode() = 0;
    
        /* Return factory compile options */
        virtual std::string getCompileOptions() = 0;
    
        /* Get the Faust DSP factory list of library dependancies */
        virtual std::vector<std::string> getLibraryList() = 0;
    
        /* Get the list of all used includes */
        virtual std::vector<std::string> getIncludePathnames() = 0;
    
        /* Get warning messages list for a given compilation */
        virtual std::vector<std::string> getWarningMessages() = 0;

        /* Return JSON description of the DSP (UI + metadata) */
        virtual std::string getJSON() = 0;
    
        /* Create a new DSP instance, to be deleted with C++ 'delete' */
        virtual ::dsp* createDSPInstance() = 0;
    
        /* Static tables initialization, possibly implemened in sub-classes*/
        virtual void classInit(int sample_rate) {};
    
        /* Set a custom memory manager to be used when creating instances */
        virtual void setMemoryManager(dsp_memory_manager* manager) = 0;
    
        /* Return the currently set custom memory manager */
        virtual dsp_memory_manager* getMemoryManager() = 0;
    
};

// Denormal handling

#if defined (__SSE__)
#include <xmmintrin.h>
#endif

class FAUST_API ScopedNoDenormals {
    
    private:
    
        intptr_t fpsr = 0;
        
        void setFpStatusRegister(intptr_t fpsr_aux) noexcept
        {
        #if defined (__arm64__) || defined (__aarch64__)
            asm volatile("msr fpcr, %0" : : "ri" (fpsr_aux));
        #elif defined (__SSE__)
            // The volatile keyword here is needed to workaround a bug in AppleClang 13.0
            // which aggressively optimises away the variable otherwise
            volatile uint32_t fpsr_w = static_cast<uint32_t>(fpsr_aux);
            _mm_setcsr(fpsr_w);
        #endif
        }
        
        void getFpStatusRegister() noexcept
        {
        #if defined (__arm64__) || defined (__aarch64__)
            asm volatile("mrs %0, fpcr" : "=r" (fpsr));
        #elif defined (__SSE__)
            fpsr = static_cast<intptr_t>(_mm_getcsr());
        #endif
        }
    
    public:
    
        ScopedNoDenormals() noexcept
        {
        #if defined (__arm64__) || defined (__aarch64__)
            intptr_t mask = (1 << 24 /* FZ */);
        #elif defined (__SSE__)
        #if defined (__SSE2__)
            intptr_t mask = 0x8040;
        #else
            intptr_t mask = 0x8000;
        #endif
        #else
            intptr_t mask = 0x0000;
        #endif
            getFpStatusRegister();
            setFpStatusRegister(fpsr | mask);
        }
        
        ~ScopedNoDenormals() noexcept
        {
            setFpStatusRegister(fpsr);
        }

};

#define AVOIDDENORMALS ScopedNoDenormals ftz_scope;

#endif

/************************** END dsp.h **************************/
/************************** BEGIN UI.h *****************************
 FAUST Architecture File
 Copyright (C) 2003-2022 GRAME, Centre National de Creation Musicale
 ---------------------------------------------------------------------
 This program is free software; you can redistribute it and/or modify
 it under the terms of the GNU Lesser General Public License as published by
 the Free Software Foundation; either version 2.1 of the License, or
 (at your option) any later version.
 
 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 GNU Lesser General Public License for more details.
 
 You should have received a copy of the GNU Lesser General Public License
 along with this program; if not, write to the Free Software
 Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 
 EXCEPTION : As a special exception, you may create a larger work
 that contains this FAUST architecture section and distribute
 that work under terms of your choice, so long as this FAUST
 architecture section is not modified.
 ********************************************************************/

#ifndef __UI_H__
#define __UI_H__


#ifndef FAUSTFLOAT
#define FAUSTFLOAT float
#endif

/*******************************************************************************
 * UI : Faust DSP User Interface
 * User Interface as expected by the buildUserInterface() method of a DSP.
 * This abstract class contains only the method that the Faust compiler can
 * generate to describe a DSP user interface.
 ******************************************************************************/

struct Soundfile;

template <typename REAL>
struct FAUST_API UIReal {
    
    UIReal() {}
    virtual ~UIReal() {}
    
    // -- widget's layouts
    
    virtual void openTabBox(const char* label) = 0;
    virtual void openHorizontalBox(const char* label) = 0;
    virtual void openVerticalBox(const char* label) = 0;
    virtual void closeBox() = 0;
    
    // -- active widgets
    
    virtual void addButton(const char* label, REAL* zone) = 0;
    virtual void addCheckButton(const char* label, REAL* zone) = 0;
    virtual void addVerticalSlider(const char* label, REAL* zone, REAL init, REAL min, REAL max, REAL step) = 0;
    virtual void addHorizontalSlider(const char* label, REAL* zone, REAL init, REAL min, REAL max, REAL step) = 0;
    virtual void addNumEntry(const char* label, REAL* zone, REAL init, REAL min, REAL max, REAL step) = 0;
    
    // -- passive widgets
    
    virtual void addHorizontalBargraph(const char* label, REAL* zone, REAL min, REAL max) = 0;
    virtual void addVerticalBargraph(const char* label, REAL* zone, REAL min, REAL max) = 0;
    
    // -- soundfiles
    
    virtual void addSoundfile(const char* label, const char* filename, Soundfile** sf_zone) = 0;
    
    // -- metadata declarations
    
    virtual void declare(REAL* /*zone*/, const char* /*key*/, const char* /*val*/) {}

    // To be used by LLVM client
    virtual int sizeOfFAUSTFLOAT() { return sizeof(FAUSTFLOAT); }
};

struct FAUST_API UI : public UIReal<FAUSTFLOAT> {
    UI() {}
    virtual ~UI() {}
#ifdef DAISY_NO_RTTI
    virtual bool isSoundUI() const { return false; }
    virtual bool isMidiInterface() const { return false; }
#endif
};

#endif
/**************************  END  UI.h **************************/
/************************** BEGIN meta.h *******************************
 FAUST Architecture File
 Copyright (C) 2003-2022 GRAME, Centre National de Creation Musicale
 ---------------------------------------------------------------------
 This program is free software; you can redistribute it and/or modify
 it under the terms of the GNU Lesser General Public License as published by
 the Free Software Foundation; either version 2.1 of the License, or
 (at your option) any later version.
 
 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 GNU Lesser General Public License for more details.
 
 You should have received a copy of the GNU Lesser General Public License
 along with this program; if not, write to the Free Software
 Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 
 EXCEPTION : As a special exception, you may create a larger work
 that contains this FAUST architecture section and distribute
 that work under terms of your choice, so long as this FAUST
 architecture section is not modified.
 ************************************************************************/

#ifndef __meta__
#define __meta__


/**
 The base class of Meta handler to be used in dsp::metadata(Meta* m) method to retrieve (key, value) metadata.
 */
struct FAUST_API Meta {
    virtual ~Meta() {}
    virtual void declare(const char* key, const char* value) = 0;
};

#endif
/**************************  END  meta.h **************************/


#ifndef FAUSTFLOAT
#define FAUSTFLOAT float
#endif 

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <math.h>
#ifndef FAUST_INT_WRAP
#define FAUST_INT_WRAP
inline int faust_wrap_add(int a, int b) { return int((unsigned int)a + (unsigned int)b); }
inline int faust_wrap_sub(int a, int b) { return int((unsigned int)a - (unsigned int)b); }
inline int faust_wrap_mul(int a, int b) { return int((unsigned int)a * (unsigned int)b); }
#endif


#ifndef FAUSTCLASS 
#define FAUSTCLASS FaustViolin
#endif

#ifdef __APPLE__ 
#define exp10f __exp10f
#define exp10 __exp10
#endif

#if defined(_WIN32)
#define RESTRICT __restrict
#else
#define RESTRICT __restrict__
#endif

class FaustViolinSIG0 {
	
  private:
	
	int iVec5[2];
	int iRec13[2];
	int fSampleRate;
	
  public:
	
	int getNumInputsFaustViolinSIG0() {
		return 0;
	}
	int getNumOutputsFaustViolinSIG0() {
		return 1;
	}
	
	void instanceInitFaustViolinSIG0(int sample_rate) {
		fSampleRate = sample_rate;
		for (int l14 = 0; l14 < 2; l14 = faust_wrap_add(l14, 1)) {
			iVec5[l14] = 0;
		}
		for (int l15 = 0; l15 < 2; l15 = faust_wrap_add(l15, 1)) {
			iRec13[l15] = 0;
		}
	}
	
	void fillFaustViolinSIG0(int count, float* table) {
		for (int i1 = 0; i1 < count; i1 = faust_wrap_add(i1, 1)) {
			iVec5[0] = 1;
			iRec13[0] = (faust_wrap_add(iVec5[1], iRec13[1])) % 65536;
			table[i1] = std::sin(9.58738e-05f * static_cast<float>(iRec13[0]));
			iVec5[1] = iVec5[0];
			iRec13[1] = iRec13[0];
		}
	}

};

static FaustViolinSIG0* newFaustViolinSIG0() { return (FaustViolinSIG0*)new FaustViolinSIG0(); }
static void deleteFaustViolinSIG0(FaustViolinSIG0* dsp) { delete dsp; }

static float FaustViolin_faustpower2_f(float value) {
	return value * value;
}
static float ftbl0FaustViolinSIG0[65536];

class FaustViolin : public dsp {
	
 private:
	
	int iVec0[2];
	int fSampleRate;
	float fConst0;
	float fConst1;
	float fConst2;
	float fConst3;
	float fConst4;
	float fConst5;
	float fConst6;
	float fConst7;
	float fConst8;
	FAUSTFLOAT fHslider0;
	float fRec2[2];
	float fRec3[2];
	FAUSTFLOAT fHslider1;
	float fRec6[2];
	FAUSTFLOAT fHslider2;
	float fRec7[2];
	float fConst9;
	float fConst10;
	int iRec9[2];
	float fVec1[2];
	float fConst11;
	float fRec8[2];
	FAUSTFLOAT fHslider3;
	float fRec10[2];
	FAUSTFLOAT fButton0;
	float fVec2[2];
	int iRec11[2];
	FAUSTFLOAT fHslider4;
	float fRec12[2];
	FAUSTFLOAT fHslider5;
	float fVec3[2];
	int IOTA0;
	float fVec4[8192];
	float fConst12;
	float fConst13;
	float fConst14;
	float fRec21[2];
	float fRec22[2];
	float fRec20[2];
	float fConst15;
	float fConst16;
	float fConst17;
	float fRec19[2];
	float fRec18[2];
	float fRec17[2];
	float fRec16[2];
	float fRec15[2];
	float fConst18;
	float fRec14[2];
	float fConst19;
	float fConst20;
	float fConst21;
	FAUSTFLOAT fHslider6;
	float fRec24[2];
	float fConst22;
	float fRec23[2];
	FAUSTFLOAT fHslider7;
	FAUSTFLOAT fHslider8;
	float fRec25[2];
	FAUSTFLOAT fHslider9;
	float fRec26[2];
	float fRec4[2];
	float fVec6[8192];
	float fRec5[2];
	float fRec1[2];
	float fRec0[3];
	float fConst23;
	float fConst24;
	float fConst25;
	float fConst26;
	float fConst27;
	float fConst28;
	float fConst29;
	float fRec27[3];
	float fConst30;
	float fConst31;
	float fConst32;
	float fConst33;
	float fConst34;
	float fConst35;
	float fConst36;
	float fRec28[3];
	float fConst37;
	float fConst38;
	float fConst39;
	float fConst40;
	float fConst41;
	float fConst42;
	float fConst43;
	float fRec29[3];
	float fConst44;
	float fConst45;
	float fConst46;
	float fConst47;
	float fConst48;
	float fConst49;
	float fConst50;
	float fRec30[3];
	float fConst51;
	
 public:
	FaustViolin() {
	}
	
	FaustViolin(const FaustViolin&) = default;
	
	virtual ~FaustViolin() = default;
	
	FaustViolin& operator=(const FaustViolin&) = default;
	
	void metadata(Meta* m) { 
		m->declare("basics.lib/name", "Faust Basic Element Library");
		m->declare("basics.lib/version", "1.23.0");
		m->declare("compile_options", "-a C:/Projekte/PhysModSynth/dsp/faust_arch.h -lang cpp -i -fpga-mem-th 4 -ct 1 -cn FaustViolin -es 1 -mcd 16 -mdd 1024 -mdy 33 -single -ftz 0");
		m->declare("delays.lib/fdelay4:author", "Julius O. Smith III");
		m->declare("delays.lib/fdelayltv:author", "Julius O. Smith III");
		m->declare("delays.lib/name", "Faust Delay Library");
		m->declare("delays.lib/version", "1.2.0");
		m->declare("description", "Gestrichene Saite: Bogen-Reibung in der Rueckkopplung (Wellenleiter nach Smith / STK)");
		m->declare("envelopes.lib/asr:author", "Yann Orlarey, Stéphane Letz");
		m->declare("envelopes.lib/author", "GRAME");
		m->declare("envelopes.lib/copyright", "GRAME");
		m->declare("envelopes.lib/license", "LicenseRef-LGPL-2.1-or-later-with-Faust-exception");
		m->declare("envelopes.lib/name", "Faust Envelope Library");
		m->declare("envelopes.lib/version", "1.3.0");
		m->declare("filename", "Violin.dsp");
		m->declare("filters.lib/dcblocker:author", "Julius O. Smith III");
		m->declare("filters.lib/dcblocker:copyright", "Copyright (C) 2003-2019 by Julius O. Smith III <jos@ccrma.stanford.edu>");
		m->declare("filters.lib/dcblocker:license", "LicenseRef-STK-4.3");
		m->declare("filters.lib/fir:author", "Julius O. Smith III");
		m->declare("filters.lib/fir:copyright", "Copyright (C) 2003-2019 by Julius O. Smith III <jos@ccrma.stanford.edu>");
		m->declare("filters.lib/fir:license", "LicenseRef-STK-4.3");
		m->declare("filters.lib/iir:author", "Julius O. Smith III");
		m->declare("filters.lib/iir:copyright", "Copyright (C) 2003-2019 by Julius O. Smith III <jos@ccrma.stanford.edu>");
		m->declare("filters.lib/iir:license", "LicenseRef-STK-4.3");
		m->declare("filters.lib/lowpass0_highpass1:author", "Julius O. Smith III");
		m->declare("filters.lib/lowpass0_highpass1:copyright", "Copyright (C) 2003-2019 by Julius O. Smith III <jos@ccrma.stanford.edu>");
		m->declare("filters.lib/lowpass0_highpass1:license", "LicenseRef-STK-4.3");
		m->declare("filters.lib/lowpass:author", "Julius O. Smith III");
		m->declare("filters.lib/lowpass:copyright", "Copyright (C) 2003-2019 by Julius O. Smith III <jos@ccrma.stanford.edu>");
		m->declare("filters.lib/lowpass:license", "LicenseRef-STK-4.3");
		m->declare("filters.lib/name", "Faust Filters Library");
		m->declare("filters.lib/nlf2:author", "Julius O. Smith III");
		m->declare("filters.lib/nlf2:copyright", "Copyright (C) 2003-2019 by Julius O. Smith III <jos@ccrma.stanford.edu>");
		m->declare("filters.lib/nlf2:license", "LicenseRef-STK-4.3");
		m->declare("filters.lib/pole:author", "Julius O. Smith III");
		m->declare("filters.lib/pole:copyright", "Copyright (C) 2003-2019 by Julius O. Smith III <jos@ccrma.stanford.edu>");
		m->declare("filters.lib/pole:license", "LicenseRef-STK-4.3");
		m->declare("filters.lib/resonbp:author", "Julius O. Smith III");
		m->declare("filters.lib/resonbp:copyright", "Copyright (C) 2003-2019 by Julius O. Smith III <jos@ccrma.stanford.edu>");
		m->declare("filters.lib/resonbp:license", "LicenseRef-STK-4.3");
		m->declare("filters.lib/tf1:author", "Julius O. Smith III");
		m->declare("filters.lib/tf1:copyright", "Copyright (C) 2003-2019 by Julius O. Smith III <jos@ccrma.stanford.edu>");
		m->declare("filters.lib/tf1:license", "LicenseRef-STK-4.3");
		m->declare("filters.lib/tf1s:author", "Julius O. Smith III");
		m->declare("filters.lib/tf1s:copyright", "Copyright (C) 2003-2019 by Julius O. Smith III <jos@ccrma.stanford.edu>");
		m->declare("filters.lib/tf1s:license", "LicenseRef-STK-4.3");
		m->declare("filters.lib/tf2:author", "Julius O. Smith III");
		m->declare("filters.lib/tf2:copyright", "Copyright (C) 2003-2019 by Julius O. Smith III <jos@ccrma.stanford.edu>");
		m->declare("filters.lib/tf2:license", "LicenseRef-STK-4.3");
		m->declare("filters.lib/tf2s:author", "Julius O. Smith III");
		m->declare("filters.lib/tf2s:copyright", "Copyright (C) 2003-2019 by Julius O. Smith III <jos@ccrma.stanford.edu>");
		m->declare("filters.lib/tf2s:license", "LicenseRef-STK-4.3");
		m->declare("filters.lib/version", "1.9.0");
		m->declare("filters.lib/zero:author", "Julius O. Smith III");
		m->declare("filters.lib/zero:copyright", "Copyright (C) 2003-2019 by Julius O. Smith III <jos@ccrma.stanford.edu>");
		m->declare("filters.lib/zero:license", "LicenseRef-STK-4.3");
		m->declare("maths.lib/author", "GRAME");
		m->declare("maths.lib/copyright", "GRAME");
		m->declare("maths.lib/license", "LicenseRef-LGPL-2.1-or-later-with-Faust-exception");
		m->declare("maths.lib/name", "Faust Math Library");
		m->declare("maths.lib/version", "2.9.0");
		m->declare("name", "Violine");
		m->declare("noises.lib/name", "Faust Noise Generator Library");
		m->declare("noises.lib/version", "1.6.0");
		m->declare("oscillators.lib/name", "Faust Oscillator Library");
		m->declare("oscillators.lib/version", "1.8.0");
		m->declare("platform.lib/name", "Generic Platform Library");
		m->declare("platform.lib/version", "1.3.0");
		m->declare("signals.lib/name", "Faust Routing Library");
		m->declare("signals.lib/version", "1.7.0");
		m->declare("visual", "bowed");
	}

	virtual int getNumInputs() {
		return 0;
	}
	virtual int getNumOutputs() {
		return 1;
	}
	
	static void classInit(int sample_rate) {
		FaustViolinSIG0* sig0 = newFaustViolinSIG0();
		sig0->instanceInitFaustViolinSIG0(sample_rate);
		sig0->fillFaustViolinSIG0(65536, ftbl0FaustViolinSIG0);
		deleteFaustViolinSIG0(sig0);
	}
	
	virtual void instanceConstants(int sample_rate) {
		fSampleRate = sample_rate;
		fConst0 = std::min<float>(1.92e+05f, std::max<float>(1.0f, static_cast<float>(fSampleRate)));
		fConst1 = std::tan(8482.3f / fConst0);
		fConst2 = 2.0f * (1.0f - 1.0f / FaustViolin_faustpower2_f(fConst1));
		fConst3 = 1.0f / fConst1;
		fConst4 = (fConst3 + -0.33333334f) / fConst1 + 1.0f;
		fConst5 = (fConst3 + 0.33333334f) / fConst1 + 1.0f;
		fConst6 = 1.0f / fConst5;
		fConst7 = 44.1f / fConst0;
		fConst8 = 1.0f - fConst7;
		fConst9 = 1.0f / std::tan(18849.557f / fConst0);
		fConst10 = 1.0f - fConst9;
		fConst11 = 1.0f / (fConst9 + 1.0f);
		fConst12 = 4.3982296f / fConst0;
		fConst13 = std::cos(fConst12);
		fConst14 = std::sin(fConst12);
		fConst15 = 1.0f / std::tan(2.1991148f / fConst0);
		fConst16 = 1.0f - fConst15;
		fConst17 = 1.0f / (fConst15 + 1.0f);
		fConst18 = 1.0f / fConst0;
		fConst19 = std::exp(-(2.857143f / fConst0));
		fConst20 = 1.0f / std::max<float>(1.0f, 0.3f * fConst0);
		fConst21 = 1.0f / std::max<float>(1.0f, 0.6f * fConst0);
		fConst22 = 0.006f * (1.0f - fConst19);
		fConst23 = 1.0f / (fConst1 * fConst5);
		fConst24 = std::tan(1445.1326f / fConst0);
		fConst25 = 2.0f * (1.0f - 1.0f / FaustViolin_faustpower2_f(fConst24));
		fConst26 = 1.0f / fConst24;
		fConst27 = (fConst26 + -0.1f) / fConst24 + 1.0f;
		fConst28 = (fConst26 + 0.1f) / fConst24 + 1.0f;
		fConst29 = 1.0f / fConst28;
		fConst30 = 1.0f / (fConst24 * fConst28);
		fConst31 = std::tan(1727.876f / fConst0);
		fConst32 = 2.0f * (1.0f - 1.0f / FaustViolin_faustpower2_f(fConst31));
		fConst33 = 1.0f / fConst31;
		fConst34 = (fConst33 + -0.083333336f) / fConst31 + 1.0f;
		fConst35 = (fConst33 + 0.083333336f) / fConst31 + 1.0f;
		fConst36 = 1.0f / fConst35;
		fConst37 = 0.4f / (fConst31 * fConst35);
		fConst38 = std::tan(863.938f / fConst0);
		fConst39 = 2.0f * (1.0f - 1.0f / FaustViolin_faustpower2_f(fConst38));
		fConst40 = 1.0f / fConst38;
		fConst41 = (fConst40 + -0.125f) / fConst38 + 1.0f;
		fConst42 = (fConst40 + 0.125f) / fConst38 + 1.0f;
		fConst43 = 1.0f / fConst42;
		fConst44 = 0.6f / (fConst38 * fConst42);
		fConst45 = std::tan(3455.752f / fConst0);
		fConst46 = 2.0f * (1.0f - 1.0f / FaustViolin_faustpower2_f(fConst45));
		fConst47 = 1.0f / fConst45;
		fConst48 = (fConst47 + -0.16666667f) / fConst45 + 1.0f;
		fConst49 = (fConst47 + 0.16666667f) / fConst45 + 1.0f;
		fConst50 = 1.0f / fConst49;
		fConst51 = 0.3f / (fConst45 * fConst49);
	}
	
	virtual void instanceResetUserInterface() {
		fHslider0 = static_cast<FAUSTFLOAT>(0.6f);
		fHslider1 = static_cast<FAUSTFLOAT>(0.45f);
		fHslider2 = static_cast<FAUSTFLOAT>(0.2f);
		fHslider3 = static_cast<FAUSTFLOAT>(0.0f);
		fButton0 = static_cast<FAUSTFLOAT>(0.0f);
		fHslider4 = static_cast<FAUSTFLOAT>(0.15f);
		fHslider5 = static_cast<FAUSTFLOAT>(0.08f);
		fHslider6 = static_cast<FAUSTFLOAT>(0.3f);
		fHslider7 = static_cast<FAUSTFLOAT>(2.2e+02f);
		fHslider8 = static_cast<FAUSTFLOAT>(0.5f);
		fHslider9 = static_cast<FAUSTFLOAT>(0.12f);
	}
	
	virtual void instanceClear() {
		for (int l0 = 0; l0 < 2; l0 = faust_wrap_add(l0, 1)) {
			iVec0[l0] = 0;
		}
		for (int l1 = 0; l1 < 2; l1 = faust_wrap_add(l1, 1)) {
			fRec2[l1] = 0.0f;
		}
		for (int l2 = 0; l2 < 2; l2 = faust_wrap_add(l2, 1)) {
			fRec3[l2] = 0.0f;
		}
		for (int l3 = 0; l3 < 2; l3 = faust_wrap_add(l3, 1)) {
			fRec6[l3] = 0.0f;
		}
		for (int l4 = 0; l4 < 2; l4 = faust_wrap_add(l4, 1)) {
			fRec7[l4] = 0.0f;
		}
		for (int l5 = 0; l5 < 2; l5 = faust_wrap_add(l5, 1)) {
			iRec9[l5] = 0;
		}
		for (int l6 = 0; l6 < 2; l6 = faust_wrap_add(l6, 1)) {
			fVec1[l6] = 0.0f;
		}
		for (int l7 = 0; l7 < 2; l7 = faust_wrap_add(l7, 1)) {
			fRec8[l7] = 0.0f;
		}
		for (int l8 = 0; l8 < 2; l8 = faust_wrap_add(l8, 1)) {
			fRec10[l8] = 0.0f;
		}
		for (int l9 = 0; l9 < 2; l9 = faust_wrap_add(l9, 1)) {
			fVec2[l9] = 0.0f;
		}
		for (int l10 = 0; l10 < 2; l10 = faust_wrap_add(l10, 1)) {
			iRec11[l10] = 0;
		}
		for (int l11 = 0; l11 < 2; l11 = faust_wrap_add(l11, 1)) {
			fRec12[l11] = 0.0f;
		}
		for (int l12 = 0; l12 < 2; l12 = faust_wrap_add(l12, 1)) {
			fVec3[l12] = 0.0f;
		}
		IOTA0 = 0;
		for (int l13 = 0; l13 < 8192; l13 = faust_wrap_add(l13, 1)) {
			fVec4[l13] = 0.0f;
		}
		for (int l16 = 0; l16 < 2; l16 = faust_wrap_add(l16, 1)) {
			fRec21[l16] = 0.0f;
		}
		for (int l17 = 0; l17 < 2; l17 = faust_wrap_add(l17, 1)) {
			fRec22[l17] = 0.0f;
		}
		for (int l18 = 0; l18 < 2; l18 = faust_wrap_add(l18, 1)) {
			fRec20[l18] = 0.0f;
		}
		for (int l19 = 0; l19 < 2; l19 = faust_wrap_add(l19, 1)) {
			fRec19[l19] = 0.0f;
		}
		for (int l20 = 0; l20 < 2; l20 = faust_wrap_add(l20, 1)) {
			fRec18[l20] = 0.0f;
		}
		for (int l21 = 0; l21 < 2; l21 = faust_wrap_add(l21, 1)) {
			fRec17[l21] = 0.0f;
		}
		for (int l22 = 0; l22 < 2; l22 = faust_wrap_add(l22, 1)) {
			fRec16[l22] = 0.0f;
		}
		for (int l23 = 0; l23 < 2; l23 = faust_wrap_add(l23, 1)) {
			fRec15[l23] = 0.0f;
		}
		for (int l24 = 0; l24 < 2; l24 = faust_wrap_add(l24, 1)) {
			fRec14[l24] = 0.0f;
		}
		for (int l25 = 0; l25 < 2; l25 = faust_wrap_add(l25, 1)) {
			fRec24[l25] = 0.0f;
		}
		for (int l26 = 0; l26 < 2; l26 = faust_wrap_add(l26, 1)) {
			fRec23[l26] = 0.0f;
		}
		for (int l27 = 0; l27 < 2; l27 = faust_wrap_add(l27, 1)) {
			fRec25[l27] = 0.0f;
		}
		for (int l28 = 0; l28 < 2; l28 = faust_wrap_add(l28, 1)) {
			fRec26[l28] = 0.0f;
		}
		for (int l29 = 0; l29 < 2; l29 = faust_wrap_add(l29, 1)) {
			fRec4[l29] = 0.0f;
		}
		for (int l30 = 0; l30 < 8192; l30 = faust_wrap_add(l30, 1)) {
			fVec6[l30] = 0.0f;
		}
		for (int l31 = 0; l31 < 2; l31 = faust_wrap_add(l31, 1)) {
			fRec5[l31] = 0.0f;
		}
		for (int l32 = 0; l32 < 2; l32 = faust_wrap_add(l32, 1)) {
			fRec1[l32] = 0.0f;
		}
		for (int l33 = 0; l33 < 3; l33 = faust_wrap_add(l33, 1)) {
			fRec0[l33] = 0.0f;
		}
		for (int l34 = 0; l34 < 3; l34 = faust_wrap_add(l34, 1)) {
			fRec27[l34] = 0.0f;
		}
		for (int l35 = 0; l35 < 3; l35 = faust_wrap_add(l35, 1)) {
			fRec28[l35] = 0.0f;
		}
		for (int l36 = 0; l36 < 3; l36 = faust_wrap_add(l36, 1)) {
			fRec29[l36] = 0.0f;
		}
		for (int l37 = 0; l37 < 3; l37 = faust_wrap_add(l37, 1)) {
			fRec30[l37] = 0.0f;
		}
	}
	
	virtual void init(int sample_rate) {
		classInit(sample_rate);
		instanceInit(sample_rate);
	}
	
	virtual void instanceInit(int sample_rate) {
		instanceConstants(sample_rate);
		instanceResetUserInterface();
		instanceClear();
	}
	
	virtual FaustViolin* clone() {
		return new FaustViolin(*this);
	}
	
	virtual int getSampleRate() {
		return fSampleRate;
	}
	
	virtual void buildUserInterface(UI* ui_interface) {
		ui_interface->openVerticalBox("Violine");
		ui_interface->declare(&fHslider5, "scale", "log");
		ui_interface->declare(&fHslider5, "unit", "s");
		ui_interface->addHorizontalSlider("Attack", &fHslider5, FAUSTFLOAT(0.08f), FAUSTFLOAT(0.005f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->declare(&fHslider1, "tooltip", "Andruck des Bogens: wenig = fluechtig, viel = kratzig");
		ui_interface->addHorizontalSlider("Bow Force", &fHslider1, FAUSTFLOAT(0.45f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->declare(&fHslider2, "tooltip", "Rauschen der Bogenhaare, waechst mit dem Andruck");
		ui_interface->addHorizontalSlider("Bow Noise", &fHslider2, FAUSTFLOAT(0.2f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->declare(&fHslider9, "tooltip", "Abstand vom Steg. Klein = sul ponticello (hell), gross = sul tasto (weich). MPE-Y verschiebt ihn.");
		ui_interface->addHorizontalSlider("Bow Position", &fHslider9, FAUSTFLOAT(0.12f), FAUSTFLOAT(0.04f), FAUSTFLOAT(0.4f), FAUSTFLOAT(0.001f));
		ui_interface->declare(&fHslider0, "tooltip", "Hoehenverlust an Steg und Fingern");
		ui_interface->addHorizontalSlider("Brightness", &fHslider0, FAUSTFLOAT(0.6f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->declare(&fHslider4, "scale", "log");
		ui_interface->declare(&fHslider4, "unit", "s");
		ui_interface->addHorizontalSlider("Release", &fHslider4, FAUSTFLOAT(0.15f), FAUSTFLOAT(0.01f), FAUSTFLOAT(3.0f), FAUSTFLOAT(0.001f));
		ui_interface->declare(&fHslider6, "tooltip", "Tiefe des Vibratos. Setzt verzoegert ein, Tempo schwankt leicht.");
		ui_interface->addHorizontalSlider("Vibrato", &fHslider6, FAUSTFLOAT(0.3f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("freq", &fHslider7, FAUSTFLOAT(2.2e+02f), FAUSTFLOAT(2e+01f), FAUSTFLOAT(1.2e+04f), FAUSTFLOAT(0.01f));
		ui_interface->addButton("gate", &fButton0);
		ui_interface->addHorizontalSlider("pressure", &fHslider3, FAUSTFLOAT(0.0f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("timbre", &fHslider8, FAUSTFLOAT(0.5f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->closeBox();
	}
	
	virtual void compute(int count, FAUSTFLOAT** RESTRICT inputs, FAUSTFLOAT** RESTRICT outputs) {
		FAUSTFLOAT* output0 = outputs[0];
		float fSlow0 = fConst7 * static_cast<float>(fHslider0);
		float fSlow1 = fConst7 * static_cast<float>(fHslider1);
		float fSlow2 = fConst7 * static_cast<float>(fHslider2);
		float fSlow3 = fConst7 * static_cast<float>(fHslider3);
		float fSlow4 = static_cast<float>(fButton0);
		int iSlow5 = fSlow4 == 0.0f;
		float fSlow6 = 1.0f / std::max<float>(1.0f, fConst0 * static_cast<float>(fHslider4));
		float fSlow7 = 1.0f / std::max<float>(1.0f, fConst0 * static_cast<float>(fHslider5));
		float fSlow8 = fConst7 * static_cast<float>(fHslider6);
		float fSlow9 = fConst0 / static_cast<float>(fHslider7);
		float fSlow10 = fConst7 * static_cast<float>(fHslider8);
		float fSlow11 = fConst7 * static_cast<float>(fHslider9);
		for (int i0 = 0; i0 < count; i0 = faust_wrap_add(i0, 1)) {
			iVec0[0] = 1;
			fRec2[0] = fSlow0 + fConst8 * fRec2[1];
			float fTemp0 = 0.6f * (1.0f - fRec2[0]);
			float fTemp1 = 0.85f - fTemp0;
			float fTemp2 = 0.15f + fTemp0;
			fRec3[0] = fRec3[1] * fTemp2 + fRec4[1];
			fRec6[0] = fSlow1 + fConst8 * fRec6[1];
			fRec7[0] = fSlow2 + fConst8 * fRec7[1];
			iRec9[0] = faust_wrap_add(12345, faust_wrap_mul(1103515245, iRec9[1]));
			float fTemp3 = static_cast<float>(iRec9[0]);
			fVec1[0] = fTemp3;
			fRec8[0] = fConst11 * (4.656613e-10f * (fTemp3 + fVec1[1]) - fConst10 * fRec8[1]);
			fRec10[0] = fSlow3 + fConst8 * fRec10[1];
			fVec2[0] = fSlow4;
			iRec11[0] = faust_wrap_mul(iSlow5, faust_wrap_add(1, iRec11[1]));
			float fTemp4 = static_cast<float>(iRec11[0]);
			fRec12[0] = fSlow4 + fRec12[1] * static_cast<float>(fVec2[1] >= fSlow4);
			float fTemp5 = 1.002004f * std::max<float>(0.0f, -0.002f + std::max<float>(0.0f, std::min<float>(fSlow7 * fRec12[0], 1.0f) - fSlow6 * fTemp4) * fRec10[0]);
			float fTemp6 = static_cast<float>(fTemp5 > 0.0005f);
			float fTemp7 = fRec3[0] * fTemp1;
			fVec3[0] = fTemp7;
			float fTemp8 = 0.995f * (fRec5[1] + fTemp7) + fTemp6 * (0.03f + 0.22f * std::pow(fTemp5, 0.7f) + 0.04f * fRec8[0] * fRec7[0] * (0.4f + fRec6[0]));
			float fTemp9 = fTemp6 * fTemp8 * std::min<float>(1.0f, std::pow(0.75f + std::fabs(fTemp8 * (5.0f - 4.0f * fRec6[0])), -4.0f));
			float fTemp10 = fTemp9 - 0.995f * fRec5[1];
			fVec4[IOTA0 & 8191] = fTemp10;
			int iTemp11 = faust_wrap_sub(1, iVec0[1]);
			fRec21[0] = fConst14 * fRec22[1] + fConst13 * fRec21[1];
			fRec22[0] = static_cast<float>(iTemp11) - fConst14 * fRec21[1] + fConst13 * fRec22[1];
			int iTemp12 = (fRec21[1] <= 0.0f) & (fRec21[0] > 0.0f);
			fRec20[0] = fRec20[1] * static_cast<float>(faust_wrap_sub(1, iTemp12)) + 4.656613e-10f * fTemp3 * static_cast<float>(iTemp12);
			fRec19[0] = -(fConst17 * (fConst16 * fRec19[1] - (fRec20[1] + fRec20[0])));
			fRec18[0] = -(fConst17 * (fConst16 * fRec18[1] - (fRec19[1] + fRec19[0])));
			fRec17[0] = -(fConst17 * (fConst16 * fRec17[1] - (fRec18[1] + fRec18[0])));
			fRec16[0] = -(fConst17 * (fConst16 * fRec16[1] - (fRec17[1] + fRec17[0])));
			fRec15[0] = -(fConst17 * (fConst16 * fRec15[1] - (fRec16[1] + fRec16[0])));
			float fTemp13 = ((iTemp11) ? 0.0f : fRec14[1] + fConst18 * (5.5f + 0.6f * fRec15[0]));
			fRec14[0] = fTemp13 - std::floor(fTemp13);
			fRec24[0] = fSlow8 + fConst8 * fRec24[1];
			fRec23[0] = fConst22 * fRec24[0] * std::max<float>(0.0f, std::min<float>(fConst21 * fRec12[0], 1.0f) - fConst20 * fTemp4) + fConst19 * fRec23[1];
			float fTemp14 = -2.0f - fTemp2 / fTemp1 + fSlow9 / (1.0f + fRec23[0] * ftbl0FaustViolinSIG0[std::max<int>(0, std::min<int>(static_cast<int>(65536.0f * fRec14[0]), 65535))]);
			fRec25[0] = fSlow10 + fConst8 * fRec25[1];
			fRec26[0] = fSlow11 + fConst8 * fRec26[1];
			float fTemp15 = std::max<float>(0.02f, std::min<float>(0.45f, fRec26[0] + 0.15f * (-0.5f + fRec25[0])));
			float fTemp16 = std::max<float>(1.0f, fTemp15 * fTemp14);
			float fTemp17 = -1.499995f + fTemp16;
			int iTemp18 = static_cast<int>(fTemp17);
			float fTemp19 = std::floor(fTemp17);
			float fTemp20 = -3.0f - fTemp19 + fTemp16;
			float fTemp21 = -2.0f - fTemp19 + fTemp16;
			float fTemp22 = -1.0f - fTemp19 + fTemp16;
			float fTemp23 = fTemp16 - fTemp19;
			float fTemp24 = fTemp23 * fTemp22;
			float fTemp25 = fTemp24 * fTemp21;
			fRec4[0] = (-4.0f - fTemp19 + fTemp16) * (fTemp20 * (fTemp21 * (0.041666668f * fVec4[(faust_wrap_sub(IOTA0, std::min<int>(4096, std::max<int>(0, iTemp18)))) & 8191] * fTemp22 - 0.16666667f * fTemp23 * fVec4[(faust_wrap_sub(IOTA0, std::min<int>(4096, std::max<int>(0, faust_wrap_add(1, iTemp18))))) & 8191]) + 0.25f * fTemp24 * fVec4[(faust_wrap_sub(IOTA0, std::min<int>(4096, std::max<int>(0, faust_wrap_add(2, iTemp18))))) & 8191]) - 0.16666667f * fTemp25 * fVec4[(faust_wrap_sub(IOTA0, std::min<int>(4096, std::max<int>(0, faust_wrap_add(3, iTemp18))))) & 8191]) + 0.041666668f * fTemp25 * fTemp20 * fVec4[(faust_wrap_sub(IOTA0, std::min<int>(4096, std::max<int>(0, faust_wrap_add(4, iTemp18))))) & 8191];
			float fTemp26 = fTemp9 - 0.995f * fTemp7;
			fVec6[IOTA0 & 8191] = fTemp26;
			float fTemp27 = std::max<float>(1.0f, fTemp14 * (1.0f - fTemp15));
			float fTemp28 = -1.499995f + fTemp27;
			int iTemp29 = static_cast<int>(fTemp28);
			float fTemp30 = std::floor(fTemp28);
			float fTemp31 = -3.0f - fTemp30 + fTemp27;
			float fTemp32 = -2.0f - fTemp30 + fTemp27;
			float fTemp33 = -1.0f - fTemp30 + fTemp27;
			float fTemp34 = fTemp27 - fTemp30;
			float fTemp35 = fTemp34 * fTemp33;
			float fTemp36 = fTemp35 * fTemp32;
			fRec5[0] = (-4.0f - fTemp30 + fTemp27) * (fTemp31 * (fTemp32 * (0.041666668f * fVec6[(faust_wrap_sub(IOTA0, std::min<int>(4096, std::max<int>(0, iTemp29)))) & 8191] * fTemp33 - 0.16666667f * fTemp34 * fVec6[(faust_wrap_sub(IOTA0, std::min<int>(4096, std::max<int>(0, faust_wrap_add(1, iTemp29))))) & 8191]) + 0.25f * fTemp35 * fVec6[(faust_wrap_sub(IOTA0, std::min<int>(4096, std::max<int>(0, faust_wrap_add(2, iTemp29))))) & 8191]) - 0.16666667f * fTemp36 * fVec6[(faust_wrap_sub(IOTA0, std::min<int>(4096, std::max<int>(0, faust_wrap_add(3, iTemp29))))) & 8191]) + 0.041666668f * fTemp36 * fTemp31 * fVec6[(faust_wrap_sub(IOTA0, std::min<int>(4096, std::max<int>(0, faust_wrap_add(4, iTemp29))))) & 8191];
			fRec1[0] = 0.995f * (fRec1[1] - (fTemp7 - fVec3[1]));
			fRec0[0] = fRec1[0] - fConst6 * (fConst4 * fRec0[2] + fConst2 * fRec0[1]);
			fRec27[0] = fRec1[0] - fConst29 * (fConst27 * fRec27[2] + fConst25 * fRec27[1]);
			fRec28[0] = fRec1[0] - fConst36 * (fConst34 * fRec28[2] + fConst32 * fRec28[1]);
			fRec29[0] = fRec1[0] - fConst43 * (fConst41 * fRec29[2] + fConst39 * fRec29[1]);
			fRec30[0] = fRec1[0] - fConst50 * (fConst48 * fRec30[2] + fConst46 * fRec30[1]);
			output0[i0] = static_cast<FAUSTFLOAT>(0.3f * (fConst51 * (fRec30[0] - fRec30[2]) + fConst44 * (fRec29[0] - fRec29[2]) + fConst37 * (fRec28[0] - fRec28[2]) + 0.5f * (fRec1[0] + fConst30 * (fRec27[0] - fRec27[2]) + fConst23 * (fRec0[0] - fRec0[2]))));
			iVec0[1] = iVec0[0];
			fRec2[1] = fRec2[0];
			fRec3[1] = fRec3[0];
			fRec6[1] = fRec6[0];
			fRec7[1] = fRec7[0];
			iRec9[1] = iRec9[0];
			fVec1[1] = fVec1[0];
			fRec8[1] = fRec8[0];
			fRec10[1] = fRec10[0];
			fVec2[1] = fVec2[0];
			iRec11[1] = iRec11[0];
			fRec12[1] = fRec12[0];
			fVec3[1] = fVec3[0];
			IOTA0 = faust_wrap_add(IOTA0, 1);
			fRec21[1] = fRec21[0];
			fRec22[1] = fRec22[0];
			fRec20[1] = fRec20[0];
			fRec19[1] = fRec19[0];
			fRec18[1] = fRec18[0];
			fRec17[1] = fRec17[0];
			fRec16[1] = fRec16[0];
			fRec15[1] = fRec15[0];
			fRec14[1] = fRec14[0];
			fRec24[1] = fRec24[0];
			fRec23[1] = fRec23[0];
			fRec25[1] = fRec25[0];
			fRec26[1] = fRec26[0];
			fRec4[1] = fRec4[0];
			fRec5[1] = fRec5[0];
			fRec1[1] = fRec1[0];
			fRec0[2] = fRec0[1];
			fRec0[1] = fRec0[0];
			fRec27[2] = fRec27[1];
			fRec27[1] = fRec27[0];
			fRec28[2] = fRec28[1];
			fRec28[1] = fRec28[0];
			fRec29[2] = fRec29[1];
			fRec29[1] = fRec29[0];
			fRec30[2] = fRec30[1];
			fRec30[1] = fRec30[0];
		}
	}

};

#endif
