#!/usr/bin/env python3
"""Create unique local TLS identity and terminal authentication for a new LX04."""
import argparse
import os
import secrets
from datetime import datetime,timezone
from ipaddress import ip_address
from pathlib import Path
from cryptography import x509
from cryptography.hazmat.primitives import hashes,serialization
from cryptography.hazmat.primitives.asymmetric import rsa
from cryptography.x509.oid import NameOID

p=argparse.ArgumentParser()
p.add_argument("directory",help="private directory outside the Git repository")
p.add_argument("--host",required=True,help="relay IPv4/IPv6 address")
a=p.parse_args()
target=Path(a.directory).resolve()
project=Path(__file__).resolve().parents[1]
if target==project or project in target.parents:
    raise SystemExit("Choose a directory outside the source repository.")
host=ip_address(a.host)
os.umask(0o077)
target.mkdir(mode=0o700,parents=True,exist_ok=False)
key=rsa.generate_private_key(public_exponent=65537,key_size=2048)
name=x509.Name([x509.NameAttribute(NameOID.COMMON_NAME,"LX04-Relay")])
cert=(x509.CertificateBuilder().subject_name(name).issuer_name(name)
      .public_key(key.public_key()).serial_number(x509.random_serial_number())
      .not_valid_before(datetime(2020,1,1,tzinfo=timezone.utc))
      .not_valid_after(datetime(2040,1,1,tzinfo=timezone.utc))
      .add_extension(x509.SubjectAlternativeName([x509.IPAddress(host)]),False)
      .add_extension(x509.BasicConstraints(ca=True,path_length=0),True)
      .sign(key,hashes.SHA256()))
(target/"relay.key").write_bytes(key.private_bytes(serialization.Encoding.PEM,serialization.PrivateFormat.PKCS8,serialization.NoEncryption()))
(target/"relay.crt").write_bytes(cert.public_bytes(serialization.Encoding.PEM))
(target/"terminal.token").write_text(secrets.token_hex(24)+"\n")
print("Device-specific credentials created; certificate fingerprint:",cert.fingerprint(hashes.SHA256()).hex())
