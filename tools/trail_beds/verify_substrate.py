"""Before staging any Stage10 overlay, check the *actual* four cooked bed mesh preimages."""
import argparse
import hashlib
from pathlib import Path

BED_MESHES = (
    "70944cd3-f136-50b5-9b5e-2bf4a06bc3e1.vmeshc",
    "2983bc2d-a90e-5a87-ae15-04cff7962979.vmeshc",
    "854e42f9-2ece-54e2-9041-0b689d2235b2.vmeshc",
    "ee59f315-ef6a-514f-8858-ede62b03deb9.vmeshc",
)

def sha(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()

def verify(content, reference):
    content, reference = content.resolve(strict=True), reference.resolve(strict=True)
    if not content.is_dir() or not reference.is_dir():
        raise ValueError("Expected actual cooked content and private substrate reference directories")
    proof = {}
    for name in BED_MESHES:
        hits = [path for path in content.rglob(name) if path.is_file()]
        if len(hits) != 1:
            raise ValueError(f"Expected exactly one actual cooked bed mesh: {name}")
        actual = hits[0].resolve(strict=True)
        expected = (reference / name).resolve(strict=True)
        if not actual.is_relative_to(content) or not expected.is_relative_to(reference):
            raise ValueError("Refuse escaping asset paths")
        digest = sha(expected)
        if digest != sha(actual):
            raise ValueError(f"Actual cooked bed differs from the exact authoring preimage: {name}")
        proof[name] = digest
    return proof

if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("actual_content", type=Path)
    p.add_argument("private_reference", type=Path)
    args = p.parse_args()
    result = verify(args.actual_content, args.private_reference)
    for name, digest in result.items():
        print(name, digest)
    print("PASS four exact cooked substrate meshes")
