#pragma once

#include <Windows.h>
#include <Unknwn.h>

// Private OOP IME ABI used by TSF3 LocalServer activation.
// Method order matches the system proxy registered for this IID.
inline constexpr IID IID_IImeServer =
{ 0xDB6E4E9B, 0xE989, 0x4781, { 0xB7, 0xBB, 0x96, 0x0E, 0xEE, 0x67, 0x00, 0x6E } };

struct __declspec(novtable) IImeServer : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE EnableProfile(LANGID langid, REFGUID profileGuid) = 0;
    virtual HRESULT STDMETHODCALLTYPE DisableProfile(LANGID langid, REFGUID profileGuid) = 0;
};

IClassFactory* CreateImeServerFactory();
