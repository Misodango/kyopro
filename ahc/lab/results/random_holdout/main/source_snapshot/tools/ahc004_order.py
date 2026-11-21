"""The word-order ablation uses exactly the original AHC004 input and checker."""
try:
    from .ahc004 import check, generate
except ImportError:
    from ahc004 import check, generate

__all__ = ["check", "generate"]
