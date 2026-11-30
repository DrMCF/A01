#pragma once
#include <juce_graphics/juce_graphics.h>
#include "BinaryData.h"
#include <map>

// The rendered material and knob are the production assets, not a mock-up.
// Position pointers, engraved rings, button states and labels remain live.
namespace yg8surface {
inline const juce::Image& image(const juce::String& name) {
    static std::map<juce::String,juce::Image> images;
    auto& im=images[name];
    if(im.isNull()){int bytes=0;if(auto*data=BinaryData::getNamedResource((name+"_png").toRawUTF8(),bytes))im=juce::ImageCache::getFromMemory(data,bytes);}
    return im;
}
inline void well(juce::Graphics&g,juce::Rectangle<float> r,float radius=10.f) {
    if(r.getHeight()<34){
        juce::ColourGradient shade(juce::Colour(0xff11120f),r.getX(),r.getY(),juce::Colour(0xff2e2e26),r.getX(),r.getBottom(),false);g.setGradientFill(shade);g.fillRoundedRectangle(r,radius);
        g.setColour(juce::Colour(0xffb3ad99).withAlpha(.48f));g.drawRoundedRectangle(r.reduced(.5f),radius,.8f);g.setColour(juce::Colours::black.withAlpha(.8f));g.drawRoundedRectangle(r.reduced(1.7f),juce::jmax(1.f,radius-1),.7f);return;
    }
    g.setColour(juce::Colour(0xffe1ddd1).withAlpha(.7f));g.drawRoundedRectangle(r.expanded(1),radius+1,1.f);
    juce::ColourGradient rim(juce::Colour(0xff34332d),r.getX(),r.getY(),juce::Colour(0xff9e998b),r.getX(),r.getBottom(),false);
    g.setGradientFill(rim);g.fillRoundedRectangle(r,radius);
    auto inner=r.reduced(2);
    juce::ColourGradient bed(juce::Colour(0xff10100e),inner.getX(),inner.getY(),juce::Colour(0xff292823),inner.getX(),inner.getBottom(),false);
    bed.addColour(.42,juce::Colour(0xff1b1b17));g.setGradientFill(bed);g.fillRoundedRectangle(inner,radius-1);
    g.setColour(juce::Colours::black.withAlpha(.65f));g.drawRoundedRectangle(inner.reduced(.6f),radius-1,1.5f);
    g.setColour(juce::Colour(0xffc8c2ae).withAlpha(.27f));g.drawRoundedRectangle(inner.reduced(2),radius-2,.7f);
}
inline void panel(juce::Graphics&g,juce::Rectangle<float>r) {
    for(int i=7;i>0;--i){g.setColour(juce::Colours::black.withAlpha(.035f));g.fillRoundedRectangle(r.expanded((float)i).translated(0,3),22.f+(float)i);}
    juce::ColourGradient bevel(juce::Colour(0xff625f58),r.getX(),r.getY(),juce::Colour(0xff4a4842),r.getX(),r.getBottom(),false);
    bevel.addColour(.018,juce::Colour(0xffd8d5ca));bevel.addColour(.05,juce::Colour(0xffa9a69d));bevel.addColour(.94,juce::Colour(0xffddd9ce));bevel.addColour(.985,juce::Colour(0xff8e8b81));
    g.setGradientFill(bevel);g.fillRoundedRectangle(r,21);
    auto face=r.reduced(7);
    {juce::Graphics::ScopedSaveState save(g);juce::Path clip;clip.addRoundedRectangle(face,15);g.reduceClipRegion(clip);
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);g.drawImage(image("MetalFace"),face,juce::RectanglePlacement::stretchToFit);
        juce::ColourGradient sheen(juce::Colours::white.withAlpha(.08f),face.getX(),face.getY(),juce::Colours::black.withAlpha(.08f),face.getRight(),face.getBottom(),false);g.setGradientFill(sheen);g.fillRect(face);
    }
    g.setColour(juce::Colour(0xfffaf5e8).withAlpha(.8f));g.drawRoundedRectangle(r.reduced(4),18,1.1f);
    g.setColour(juce::Colours::black.withAlpha(.55f));g.drawRoundedRectangle(face.expanded(.5f),15,1.f);
    g.setColour(juce::Colours::white.withAlpha(.3f));g.drawRoundedRectangle(face.reduced(1),14,.7f);
}
inline void screw(juce::Graphics&g,float x,float y) {
    g.setColour(juce::Colours::black.withAlpha(.45f));g.fillEllipse(x-10,y-8,21,21);
    juce::ColourGradient rim(juce::Colour(0xffe4e1d5),x-6,y-8,juce::Colour(0xff48473f),x+8,y+9,false);g.setGradientFill(rim);g.fillEllipse(x-9,y-9,18,18);
    juce::ColourGradient face(juce::Colour(0xffc3c2b8),x-3,y-6,juce::Colour(0xff77766c),x+4,y+6,false);g.setGradientFill(face);g.fillEllipse(x-7,y-7,14,14);
    g.setColour(juce::Colour(0xff2a2a24));g.drawLine(x-4,y,x+4,y,2.5f);g.drawLine(x,y-4,x,y+4,2.5f);
    g.setColour(juce::Colours::white.withAlpha(.6f));g.drawLine(x-3.5f,y+1.4f,x+3.5f,y+1.4f,.65f);g.drawLine(x+1.4f,y-3.5f,x+1.4f,y+3.5f,.65f);
}
inline void knob(juce::Graphics&g,juce::Rectangle<float> bounds,float angle) {
    auto c=bounds.getCentre();float d=juce::jmin(bounds.getWidth(),bounds.getHeight())-6.f,r=d*.5f;
    juce::ColourGradient shadow(juce::Colours::black.withAlpha(.5f),c.x,c.y+5,juce::Colours::transparentBlack,c.x+r+3,c.y+5,true);g.setGradientFill(shadow);g.fillEllipse(juce::Rectangle<float>(d+6,d+10).withCentre(c.translated(0,3)));
    for(float k:{.99f,.92f}){auto ring=juce::Rectangle<float>(d*k,d*k).withCentre(c);g.setColour(juce::Colours::white.withAlpha(.5f));g.drawEllipse(ring.translated(0,1),.85f);g.setColour(juce::Colour(0xff25251e));g.drawEllipse(ring,1.2f);}
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);g.drawImage(image("KnobBody"),juce::Rectangle<float>(d*1.065f,d*1.065f).withCentre(c),juce::RectanglePlacement::stretchToFit);
    auto a=c.getPointOnCircumference(r*.61f,angle),b=c.getPointOnCircumference(r*.85f,angle);
    juce::Path p;p.startNewSubPath(a);p.lineTo(b);const float width=juce::jmax(2.2f,d*.042f);
    g.setColour(juce::Colours::black.withAlpha(.7f));g.strokePath(p,juce::PathStrokeType(width+1.4f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded),juce::AffineTransform::translation(1,1.6f));
    g.setColour(juce::Colour(0xffe8dfc5));g.strokePath(p,juce::PathStrokeType(width,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
    g.setColour(juce::Colour(0xfffff9e7));g.strokePath(p,juce::PathStrokeType(width*.4f,juce::PathStrokeType::curved,juce::PathStrokeType::rounded),juce::AffineTransform::translation(-.5f,-.5f));
}
inline const juce::Image& keyCap(int state) {
    static const auto caps=[] {
        std::array<juce::Image,3> out;const auto& sheet=image("KeyCaps");if(sheet.isNull())return out;
        for(int i=0;i<3;++i){const int start=i*sheet.getWidth()/3,end=(i+1)*sheet.getWidth()/3;
            int left=end,right=start,top=sheet.getHeight(),bottom=0;
            for(int y=0;y<sheet.getHeight();++y)for(int x=start;x<end;++x)if(sheet.getPixelAt(x,y).getAlpha()>8){left=juce::jmin(left,x);right=juce::jmax(right,x);top=juce::jmin(top,y);bottom=juce::jmax(bottom,y);}
            if(right>=left&&bottom>=top)out[(size_t)i]=sheet.getClippedImage({left,top,right-left+1,bottom-top+1});
        }return out;
    }();return caps[(size_t)juce::jlimit(0,2,state)];
}
inline void key(juce::Graphics&g,juce::Rectangle<float>r,juce::Colour c,bool lit,bool down) {
    if(r.getHeight()>62&&r.getHeight()>r.getWidth()*1.08f){
        auto face=r.reduced(.5f,0.f);if(down){face=face.translated(0,2);face.setHeight(face.getHeight()-2);}
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);g.drawImage(keyCap(lit?(c.getGreen()>c.getRed()?2:1):0),face,juce::RectanglePlacement::stretchToFit);return;
    }
    const float radius=juce::jmin(7.f,r.getHeight()*.17f);r=r.reduced(1.2f,1.f);
    g.setColour(juce::Colours::black.withAlpha(.5f));g.fillRoundedRectangle(r.translated(1,3),radius+1);
    g.setColour(juce::Colour(0xff090a08));g.fillRoundedRectangle(r,radius+1);
    auto rim=r.reduced(1.5f);juce::ColourGradient edge(juce::Colour(0xffb3ad96),rim.getX(),rim.getY(),juce::Colour(0xff37372a),rim.getX(),rim.getBottom(),false);g.setGradientFill(edge);g.fillRoundedRectangle(rim,radius);
    auto face=r.reduced(4).translated(0,down?2.f:0.f);face.setHeight(face.getHeight()-(down?2.f:0.f));
    juce::ColourGradient light(c.brighter(lit?.32f:.19f),face.getCentreX(),face.getY()+face.getHeight()*.28f,c.darker(lit?.23f:.19f),face.getRight()+face.getWidth()*.2f,face.getBottom(),true);g.setGradientFill(light);g.fillRoundedRectangle(face,radius-1);
    g.setColour(juce::Colours::white.withAlpha(lit?.55f:.6f));g.drawRoundedRectangle(face.reduced(.5f),radius-1,1.f);
    g.setColour(juce::Colours::black.withAlpha(.16f));g.drawRoundedRectangle(face.reduced(1.9f),radius-2,.7f);
    g.setColour(juce::Colours::white.withAlpha(.18f));g.drawHorizontalLine((int)face.getY()+2,face.getX()+3,face.getRight()-3);
}
inline void lamp(juce::Graphics&g,juce::Point<float>c,float d,juce::Colour colour,bool lit) {
    g.setColour(juce::Colours::black.withAlpha(.4f));g.fillEllipse(c.x-d*.5f-2,c.y-d*.5f, d+4,d+4);
    juce::ColourGradient bezel(juce::Colour(0xff979383),c.x-d*.4f,c.y-d*.4f,juce::Colour(0xff141510),c.x+d*.4f,c.y+d*.4f,false);g.setGradientFill(bezel);g.fillEllipse(juce::Rectangle<float>(d,d).withCentre(c));
    g.setColour(juce::Colour(0xff0a0c08));g.fillEllipse(juce::Rectangle<float>(d-4,d-4).withCentre(c));
    auto face=juce::Rectangle<float>(d-9,d-9).withCentre(c);juce::ColourGradient dome(colour.brighter(lit?.38f:.12f),c.x-2,c.y-3,colour.darker(lit?.18f:.28f),c.x+d*.4f,c.y+d*.4f,true);g.setGradientFill(dome);g.fillEllipse(face);
    g.setColour(juce::Colours::white.withAlpha(.5f));g.drawEllipse(face,.75f);
    g.setColour(juce::Colours::white.withAlpha(.18f));g.fillEllipse(face.withSizeKeepingCentre(face.getWidth()*.45f,face.getHeight()*.22f).translated(-d*.07f,-d*.18f));
}
}
