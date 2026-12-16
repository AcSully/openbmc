"""DFU backends separate image delivery from bootloader activation."""

from abc import ABC, abstractmethod
import hashlib

from .smp import SmpClient
from .transport import SmpTransport, SerialTransport


class DfuBackend(ABC):
    @abstractmethod
    def upload(self, image_path: str, progress=None) -> None:
        """Transfer an image to a staging area without activating it."""

    def close(self) -> None:
        """Release transport resources, if any."""

    def activate(self, image_path: str, timeout: float = 90.0) -> None:
        raise NotImplementedError("this DFU backend does not support SMP activation")


class SmpDfuBackend(DfuBackend):
    """MCUmgr image upload using any transport that carries complete SMP packets."""

    def __init__(self, transport: SmpTransport, chunk_size: int = 96):
        if not isinstance(transport, SmpTransport):
            raise TypeError("transport must implement SmpTransport")
        self.transport = transport
        self.client = SmpClient(self.transport)
        self.chunk_size = chunk_size

    def upload(self, image_path: str, progress=None) -> None:
        self.client.upload(image_path, self.chunk_size, progress)

    def activate(self, image_path: str, timeout: float = 90.0) -> None:
        digest = hashlib.sha256()
        with open(image_path, "rb") as image:
            for block in iter(lambda: image.read(1024 * 1024), b""):
                digest.update(block)
        self.client.activate_and_wait(digest.digest(), timeout=timeout)

    def close(self) -> None:
        self.transport.close()


class SmpUartDfuBackend(SmpDfuBackend):
    """Convenience backend retaining UART as the default deployment binding."""

    def __init__(self, port: str = "/dev/ttySTM3", baudrate: int = 115200,
                 timeout: float = 5.0, chunk_size: int = 96):
        super().__init__(SerialTransport(port, baudrate, timeout), chunk_size)


def load_backend(specification: str, **options) -> DfuBackend:
    """Load a backend written as ``python.module:ClassName``."""
    import importlib

    module_name, separator, class_name = specification.partition(":")
    if not separator or not module_name or not class_name:
        raise ValueError("DFU backend must be written as python.module:ClassName")
    backend_type = getattr(importlib.import_module(module_name), class_name)
    backend = backend_type(**options)
    if not isinstance(backend, DfuBackend):
        raise TypeError(f"{specification} does not implement DfuBackend")
    return backend


def load_transport(specification: str, **options) -> SmpTransport:
    """Load a transport adapter written as ``python.module:ClassName``."""
    import importlib

    module_name, separator, class_name = specification.partition(":")
    if not separator or not module_name or not class_name:
        raise ValueError("transport must be written as python.module:ClassName")
    transport_type = getattr(importlib.import_module(module_name), class_name)
    transport = transport_type(**options)
    if not isinstance(transport, SmpTransport):
        raise TypeError(f"{specification} does not implement SmpTransport")
    return transport
