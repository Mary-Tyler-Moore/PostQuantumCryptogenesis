"""Explicit pinned native-reference calls and OpenSSL library HKDF/AES-GCM.
All cryptographic algorithms are library implementations. No file I/O.
"""
import ctypes as C,ctypes.util
from n04_keys import wipe

def ptr(buf):return (C.c_ubyte*len(buf)).from_buffer(buf)

class Reference:
    def __init__(self,path):
        self.lib=C.CDLL(str(path))
        self.lib.ref_keypair_derand.argtypes=[C.c_void_p]*3
        self.lib.ref_enc_derand.argtypes=[C.c_void_p]*4
        self.lib.ref_dec.argtypes=[C.c_void_p]*3
    def keygen(self,coins):
        if len(coins)!=64:raise ValueError('reference seed length')
        ek=bytearray(800);dk=bytearray(1632)
        if self.lib.ref_keypair_derand(ptr(ek),ptr(dk),ptr(coins)):wipe(dk);raise ValueError('reference keygen')
        return ek,dk
    def encaps(self,ek,m):
        if len(ek)!=800 or len(m)!=32:raise ValueError('reference encaps length')
        c=bytearray(768);k=bytearray(32)
        if self.lib.ref_enc_derand(ptr(c),ptr(k),ptr(ek),ptr(m)):wipe(k);raise ValueError('reference encaps')
        return c,k
    def decaps(self,dk,c):
        if len(dk)!=1632 or len(c)!=768:raise ValueError('reference decaps length')
        k=bytearray(32)
        if self.lib.ref_dec(ptr(k),ptr(c),ptr(dk)):wipe(k);raise ValueError('reference decaps')
        return k

class Param(C.Structure):
    _fields_=[('key',C.c_char_p),('data_type',C.c_uint),('data',C.c_void_p),('data_size',C.c_size_t),('return_size',C.c_size_t)]

class ApplicationCrypto:
    def __init__(self):
        self.lib=C.CDLL(ctypes.util.find_library('crypto'))
        signatures={
          'EVP_KDF_fetch':([C.c_void_p,C.c_char_p,C.c_char_p],C.c_void_p),
          'EVP_KDF_CTX_new':([C.c_void_p],C.c_void_p),
          'EVP_KDF_derive':([C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(Param)],C.c_int),
          'EVP_KDF_CTX_free':([C.c_void_p],None),'EVP_KDF_free':([C.c_void_p],None),
          'EVP_CIPHER_CTX_new':([],C.c_void_p),'EVP_CIPHER_CTX_free':([C.c_void_p],None),
          'EVP_aes_256_gcm':([],C.c_void_p),
          'EVP_CIPHER_CTX_ctrl':([C.c_void_p,C.c_int,C.c_int,C.c_void_p],C.c_int),
          'OpenSSL_version':([C.c_int],C.c_char_p)}
        for name in ('Encrypt','Decrypt'):
            signatures['EVP_'+name+'Init_ex']=([C.c_void_p]*5,C.c_int)
            signatures['EVP_'+name+'Update']=([C.c_void_p,C.c_void_p,C.POINTER(C.c_int),C.c_void_p,C.c_int],C.c_int)
            signatures['EVP_'+name+'Final_ex']=([C.c_void_p,C.c_void_p,C.POINTER(C.c_int)],C.c_int)
        for name,(args,result) in signatures.items():
            f=getattr(self.lib,name);f.argtypes=args;f.restype=result
    def hkdf(self,secret,salt,info,length=32):
        out=bytearray(length);digest=C.create_string_buffer(b'SHA256');salt=bytearray(salt);info=bytearray(info)
        params=(Param*5)(Param(b'digest',4,C.cast(digest,C.c_void_p),7,0),Param(b'key',5,C.addressof(ptr(secret)),len(secret),0),Param(b'salt',5,C.addressof(ptr(salt)),len(salt),0),Param(b'info',5,C.addressof(ptr(info)),len(info),0),Param())
        kdf=self.lib.EVP_KDF_fetch(None,b'HKDF',None);ctx=self.lib.EVP_KDF_CTX_new(kdf) if kdf else None
        try:
            if not ctx or self.lib.EVP_KDF_derive(ctx,ptr(out),length,params)!=1:raise ValueError('library HKDF failed')
            return out
        except BaseException:wipe(out);raise
        finally:
            self.lib.EVP_KDF_CTX_free(ctx);self.lib.EVP_KDF_free(kdf);wipe(salt);wipe(info)
    def gcm(self,key,nonce,data,aad,tag=None):
        if len(key)!=32 or len(nonce)!=12 or (tag is not None and len(tag)!=16):raise ValueError('AEAD sizes')
        nonce=bytearray(nonce);data=bytearray(data);aad=bytearray(aad);tagbuf=bytearray(16) if tag is None else bytearray(tag)
        out=bytearray(len(data)+16);n=C.c_int();last=C.c_int();ctx=self.lib.EVP_CIPHER_CTX_new();mode='Encrypt' if tag is None else 'Decrypt'
        try:
            if not ctx:raise ValueError('AEAD allocation')
            if getattr(self.lib,'EVP_'+mode+'Init_ex')(ctx,self.lib.EVP_aes_256_gcm(),None,ptr(key),ptr(nonce))!=1:raise ValueError('AEAD init')
            if getattr(self.lib,'EVP_'+mode+'Update')(ctx,None,C.byref(n),ptr(aad),len(aad))!=1:raise ValueError('AEAD AAD')
            if getattr(self.lib,'EVP_'+mode+'Update')(ctx,ptr(out),C.byref(n),ptr(data),len(data))!=1:raise ValueError('AEAD data')
            used=n.value
            if tag is not None and self.lib.EVP_CIPHER_CTX_ctrl(ctx,0x11,16,ptr(tagbuf))!=1:raise ValueError('AEAD tag')
            if getattr(self.lib,'EVP_'+mode+'Final_ex')(ctx,C.addressof(ptr(out))+used,C.byref(last))!=1:raise ValueError('authentication failed')
            if tag is None and self.lib.EVP_CIPHER_CTX_ctrl(ctx,0x10,16,ptr(tagbuf))!=1:raise ValueError('AEAD get tag')
            result=bytearray(memoryview(out)[:used+last.value])
            return (result,bytearray(tagbuf)) if tag is None else result
        finally:
            self.lib.EVP_CIPHER_CTX_free(ctx)
            for b in (nonce,data,aad,tagbuf,out):wipe(b)
