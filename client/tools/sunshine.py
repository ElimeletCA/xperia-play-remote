#!/usr/bin/env python3
"""Authenticated GameStream setup over ADB. RTP/audio/control stay on the Xperia LAN."""
import argparse
import datetime
import hashlib
import hmac
import http.client
import ipaddress
import json
import os
from pathlib import Path
import secrets
import socket
import ssl
import struct
import subprocess
import urllib.parse
import xml.etree.ElementTree as ET

from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import padding, rsa
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
from cryptography.x509.oid import NameOID


def save(path, value):
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd, "wb") as stream:
        stream.write(value)


def identity(directory):
    os.umask(0o077)
    directory.mkdir(mode=0o700, parents=True, exist_ok=True)
    name, certfile, keyfile = (directory / n for n in ("id", "client.pem", "client-key.pem"))
    if not name.exists():
        save(name, secrets.token_hex(8).encode("ascii"))
    if not certfile.exists() and not keyfile.exists():
        key = rsa.generate_private_key(public_exponent=65537, key_size=2048)
        now = datetime.datetime.now(datetime.timezone.utc)
        subject = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, "Xperia Remote")])
        cert = (x509.CertificateBuilder().subject_name(subject).issuer_name(subject)
                .public_key(key.public_key()).serial_number(x509.random_serial_number())
                .not_valid_before(now-datetime.timedelta(days=1))
                .not_valid_after(now+datetime.timedelta(days=3650)).sign(key, hashes.SHA256()))
        save(keyfile, key.private_bytes(serialization.Encoding.PEM,
              serialization.PrivateFormat.TraditionalOpenSSL, serialization.NoEncryption()))
        save(certfile, cert.public_bytes(serialization.Encoding.PEM))
    return name.read_text().strip(), certfile, keyfile


class Host:
    def __init__(self, ip, state):
        self.ip = ip
        self.id, self.cert, self.key = identity(state)
        self.pinfile = state / (ip + ".pem")
        self.https_port = 47984

    def request(self, endpoint, params=None, tls=None, timeout=12):
        query = dict(uniqueid=self.id, uuid=secrets.token_hex(16), **(params or {}))
        path = "/" + endpoint + "?" + urllib.parse.urlencode(query)
        if tls is not None:
            # The PIN exchange authenticates the exact self-signed leaf.
            context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
            context.minimum_version = ssl.TLSVersion.TLSv1_2
            context.check_hostname = False
            context.load_verify_locations(cadata=tls.decode("ascii"))
            context.load_cert_chain(self.cert,self.key)
            connection = http.client.HTTPSConnection(self.ip,self.https_port,
                                                       timeout=timeout,context=context)
        else:
            if endpoint not in ("pair","serverinfo"):
                raise ValueError("El endpoint requiere TLS autenticado")
            connection = http.client.HTTPConnection(self.ip,47989,timeout=timeout)
        try:
            connection.connect()
            if tls is not None:
                expected=x509.load_pem_x509_certificate(tls).public_bytes(serialization.Encoding.DER)
                if not hmac.compare_digest(connection.sock.getpeercert(binary_form=True),expected):
                    raise ValueError("La identidad TLS de Sunshine no coincide")
            connection.request("GET",path)
            response=connection.getresponse()
            if response.status != 200:
                raise ValueError(f"{endpoint}: HTTP {response.status}")
            data=response.read(1024*1024+1)
            if len(data)>1024*1024:
                raise ValueError("Respuesta excesiva")
            parsed=ET.fromstring(data)
            if parsed.get("status_code","400")!="200":
                raise ValueError(f"{endpoint}: Sunshine rechazó la solicitud ({parsed.get('status_code')})")
            return parsed
        finally:
            connection.close()

    def pair(self):
        if self.pinfile.exists():
            raise ValueError("Ya hay un certificado vinculado a esta IP")
        info=self.request("serverinfo")
        self.https_port=int(info.findtext("HttpsPort","47984"))
        if int(info.findtext("appversion","0").split(".")[0]) < 7:
            raise ValueError("Solo se admite el emparejamiento SHA-256")
        pin=f"{secrets.randbelow(10000):04d}"
        print(f"Introduce este PIN en Sunshine: {pin}",flush=True)
        salt=secrets.token_bytes(16)
        aes_key=hashlib.sha256(salt+pin.encode()).digest()[:16]
        crypt=Cipher(algorithms.AES(aes_key),modes.ECB())
        client_pem=self.cert.read_bytes()
        our_cert=x509.load_pem_x509_certificate(client_pem)
        private=serialization.load_pem_private_key(self.key.read_bytes(),None)

        def step(tls=None,timeout=12,**params):
            root=self.request("pair",dict(devicename="Xperia Remote",updateState=1,**params),
                              tls=tls,timeout=timeout)
            if root.findtext("paired")!="1":
                raise ValueError("Sunshine no confirmó una etapa del emparejamiento")
            return root

        server_pem=bytes.fromhex(step(timeout=150,phrase="getservercert",salt=salt.hex(),
                                     clientcert=client_pem.hex()).findtext("plaincert",""))
        cert=x509.load_pem_x509_certificate(server_pem)
        challenge=secrets.token_bytes(16)
        cipher=crypt.encryptor()
        response=bytes.fromhex(step(clientchallenge=(cipher.update(challenge)+cipher.finalize()).hex())
                               .findtext("challengeresponse",""))
        decryptor=crypt.decryptor()
        response=decryptor.update(response)+decryptor.finalize()
        if len(response)!=48:
            raise ValueError("Challenge inválido")
        client_secret=secrets.token_bytes(16)
        digest=hashlib.sha256(response[32:]+our_cert.signature+client_secret).digest()
        cipher=crypt.encryptor()
        paired=step(serverchallengeresp=(cipher.update(digest)+cipher.finalize()).hex())
        secret=bytes.fromhex(paired.findtext("pairingsecret",""))
        if len(secret)<=16:
            raise ValueError("Falta la firma del servidor")
        cert.public_key().verify(secret[16:],secret[:16],padding.PKCS1v15(),hashes.SHA256())
        expected=hashlib.sha256(challenge+cert.signature+secret[:16]).digest()
        if not hmac.compare_digest(expected,response[:32]):
            raise ValueError("El PIN no autenticó el certificado")
        signature=private.sign(client_secret,padding.PKCS1v15(),hashes.SHA256())
        step(clientpairingsecret=(client_secret+signature).hex())
        step(tls=server_pem,phrase="pairchallenge")
        save(self.pinfile,server_pem)
        print("Emparejamiento autenticado y certificado fijado.",flush=True)

    def app_list(self):
        pinned=self.pinfile.read_bytes()
        info=self.request("serverinfo",tls=pinned)
        if info.findtext("PairStatus")!="1":
            raise ValueError("Sunshine no reconoce esta identidad")
        apps=self.request("applist",tls=pinned)
        return info, [(app.findtext("AppTitle"),app.findtext("ID")) for app in apps.findall("App")]

    def launch(self,title,bitrate,frames,resolution,slices,experiment=None):
        info,apps=self.app_list()
        match=[id for name,id in apps if name==title]
        if len(match)!=1 or not match[0].isdigit():
            raise ValueError("El título no identifica exactamente una aplicación")
        key,iv=secrets.token_bytes(16),secrets.token_bytes(4)+bytes(12)
        running=info.findtext("currentgame", "0")
        if running not in ("0", match[0]):
            raise ValueError("Sunshine tiene otra aplicación activa")
        command="resume" if running == match[0] else "launch"
        width,height=(int(value) for value in resolution.split("x"))
        response=self.request(command,dict(appid=match[0],mode=resolution+"x30",additionalStates=1,
            sops=0,rikey=key.hex(),rikeyid=int.from_bytes(iv[:4],"big",signed=True),
            hdrMode=0,localAudioPlayMode=0,surroundAudioInfo=196610,remoteControllersBitmap=1,
            gcmap=1,gcpersist=0,corever=1),tls=self.pinfile.read_bytes(),timeout=60)
        url=response.findtext("sessionUrl0","")
        if urllib.parse.urlsplit(url).scheme not in ("rtsp","rtspenc"):
            raise ValueError("Sunshine no devolvió una URL de sesión válida")
        transfer(dict(host=self.ip,appversion=info.findtext("appversion"),
                      gfeversion=info.findtext("GfeVersion",""),url=url,
                      bitrate=bitrate,frames=frames,width=width,height=height,slices=slices,**(experiment or {}),
                      key=__import__("base64").b64encode(key).decode(),
                      iv=__import__("base64").b64encode(iv).decode()))


def transfer(context):
    token=secrets.token_hex(16)
    port=int(subprocess.check_output(["adb","-d","forward","tcp:0","tcp:17745"],text=True))
    try:
        subprocess.run(["adb","-d","shell","am","start","-W","-f","0x34000000","-d",
            "xperia://m5/session","-n","org.xperialegacy.remote/.RemoteActivity",
            "--es","accept_sunshine",token],stdout=subprocess.DEVNULL,check=True,timeout=10)
        payload=json.dumps(context).encode()
        with socket.create_connection(("127.0.0.1",port),5) as wire:
            wire.sendall(token.encode()+struct.pack(">I",len(payload))+payload)
            if wire.recv(1)!=b"\x01":
                raise ValueError("El Xperia no confirmó la configuración de sesión")
        print("Contexto entregado al Xperia mediante ADB; el vídeo se recibe directamente por LAN.")
    finally:
        subprocess.run(["adb","-d","forward","--remove","tcp:"+str(port)],check=True)


CUSTOM_DEFAULTS = dict(resolution="640x360", bitrate=2000, frames=900, slices=1,
                       decode_order=False, minimum_buffers=False, render_mode=0, capture=False, credits=0)
NATIVE_PROFILE = dict(resolution="854x480", bitrate=4000, frames=1800, slices=4)
PROFILES = {
    "production": {**NATIVE_PROFILE, "frames": 0, "decode_order": True, "minimum_buffers": True, "credits": 4},
    "stable": NATIVE_PROFILE,
}


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("host",type=ipaddress.IPv4Address)
    parser.add_argument("command",choices=("pair","list","launch"))
    parser.add_argument("--title",default="Desktop")
    parser.add_argument("--profile",choices=PROFILES,help="use the validated native-resolution profile or its stable fallback")
    parser.add_argument("--session-minutes",type=int,choices=(5,15,30),
                        help="opt in to an extended session with a named profile")
    parser.add_argument("--bitrate",type=int,choices=(1000,1500,2000,3000,4000,5000))
    parser.add_argument("--frames",type=int)
    parser.add_argument("--resolution",choices=("640x360","854x480"))
    parser.add_argument("--slices",type=int,choices=(1,4))
    parser.add_argument("--decode-order",action="store_true",default=None,help="test Qualcomm decode order on a stream without reordered pictures")
    parser.add_argument("--minimum-buffers",action="store_true",default=None,help="request the minimum output buffer count reported by OMX")
    parser.add_argument("--render-mode",type=int,choices=(0,1,3))
    parser.add_argument("--capture",action="store_true",default=None,help="save a private sample of the controlled desktop pattern on the Xperia")
    parser.add_argument("--credits",type=int,choices=range(4,13))
    parser.add_argument("--state",type=Path,default=Path.home()/".xperia-remote"/"sunshine")
    args=parser.parse_args()
    if not args.host.is_private or args.host.is_unspecified or args.host.is_link_local:
        parser.error("Utiliza la IP privada de la laptop en la LAN")
    overrides={name:getattr(args,name) for name in CUSTOM_DEFAULTS if getattr(args,name) is not None}
    if args.command!="launch" and (args.profile or overrides or args.session_minutes):
        parser.error("Las opciones de vídeo solo se aplican a launch")
    if args.profile and overrides:
        parser.error("Para cambiar parámetros de vídeo, ejecuta launch sin --profile")
    if args.session_minutes and not args.profile:
        parser.error("--session-minutes requiere --profile production o stable")
    host=Host(str(args.host),args.state)
    if args.command=="pair":
        host.pair()
    elif args.command=="list":
        info,apps=host.app_list()
        print("Sunshine:",info.findtext("hostname"),"versión:",info.findtext("appversion"))
        for title,id in apps: print(id,title)
    else:
        settings={**CUSTOM_DEFAULTS,**(PROFILES[args.profile] if args.profile else overrides)}
        frames=settings.pop("frames")
        if args.frames is not None and not 120<=frames<=1800:
            parser.error("--frames debe estar entre 120 y 1800")
        if args.session_minutes:
            frames=args.session_minutes*60*30
        if settings["capture"] and frames>360:
            parser.error("--capture admite un máximo de 360 AU")
        host.launch(args.title,settings.pop("bitrate"),frames,settings.pop("resolution"),
                    settings.pop("slices"),settings)
if __name__=="__main__":
    main()
