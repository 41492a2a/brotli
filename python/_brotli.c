#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define PY_SSIZE_T_CLEAN 1
#include <Python.h>
#include <bytesobject.h>
#include <structmember.h>

#include <brotli/types.h>
#include <brotli/decode.h>
#include <brotli/encode.h>

#if PY_MAJOR_VERSION >= 3
#define PY_BYTE_LIKE_ARG "y*"
#define PY_GET_TYPE(O) (Py_TYPE(O))
#else
#define PY_BYTE_LIKE_ARG "s*"
#define PY_GET_TYPE ((O)->ob_type)
#endif

#define BrotliError PyExc_RuntimeError

static const char kOomError[] = "brotli: unable to allocate memory";
static const char kOutputLimitError[] =
    "brotli: output buffer size limit reached";
static const char kInvalidModeError[] = "brotli: invalid mode";
static const char kInvalidQualityError[] =
    "brotli: invalid quality; range is 0 to 11";
static const char kInvalidLgwinError[] =
    "brotli: invalid lgwin; range is 10 to 24";
static const char kInvalidLgblockError[] =
    "brotli: invalid lgblock; range is 16 to 24, or 0";
static const char kCompressProcessError[] =
    "brotli: encoder failed while processing the stream";
static const char kCompressFlushError[] =
    "brotli: encoder failed while flushing the stream";
static const char kCompressFinishError[] =
    "brotli: encoder failed while finishing the stream";
static const char kCompressCreateError[] =
    "brotli: failed to create native encoder instance";
static const char kDecompressCreateError[] =
    "brotli: failed to create native decoder instance";
static const char kDecompressSinkError[] =
    "brotli: decoder process called with data when 'can_accept_more_data()' is "
    "False";
static const char kDecompressProcessError[] =
    "brotli: decoder failed while processing the stream";
static const char kDecompressFailedError[] = "brotli: decompressor failed";

// clang-format off
PyDoc_STRVAR(brotli_Compressor_doc,
"An object to compress a byte string.\n"
"\n"
"Signature:\n"
"  Compressor(mode=MODE_GENERIC, quality=11, lgwin=22, lgblock=0)\n"
"\n"
"Args:\n"
"  mode (int, optional): The compression mode can be MODE_GENERIC (default),\n"
"    MODE_TEXT (for UTF-8 format text input) or MODE_FONT (for WOFF 2.0).\n"
"  quality (int, optional): Controls the compression-speed vs compression-\n"
"    density tradeoff. The higher the quality, the slower the compression.\n"
"    Range is 0 to 11. Defaults to 11.\n"
"  lgwin (int, optional): Base 2 logarithm of the sliding window size. Range\n"
"    is 10 to 24. Defaults to 22.\n"
"  lgblock (int, optional): Base 2 logarithm of the maximum input block size.\n"
"    Range is 16 to 24. If set to 0, the value will be set based on the\n"
"    quality. Defaults to 0.\n"
"\n"
"Raises:\n"
"  brotli.error: If arguments are invalid.\n");
PyDoc_STRVAR(brotli_Compressor_process_doc,
"Process 'string' for compression, returning a string that contains\n"
"compressed output data. This data should be concatenated to the output\n"
"produced by any preceding calls to the 'process()' or 'flush()' methods.\n"
"Some or all of the input may be kept in internal buffers for later\n"
"processing, and the compressed output data may be empty until enough input\n"
"has been accumulated.\n"
"\n"
"Signature:\n"
"  process(string)\n"
"\n"
"Args:\n"
"  string (bytes): The input data\n"
"\n"
"Returns:\n"
"  The compressed output data (bytes)\n"
"\n"
"Raises:\n"
"  brotli.error: If compression fails\n");
PyDoc_STRVAR(brotli_Compressor_flush_doc,
"Process all pending input, returning a string containing the remaining\n"
"compressed data. This data should be concatenated to the output produced by\n"
"any preceding calls to the 'process()' or 'flush()' methods.\n"
"\n"
"Signature:\n"
"  flush()\n"
"\n"
"Returns:\n"
"  The compressed output data (bytes)\n"
"\n"
"Raises:\n"
"  brotli.error: If compression fails\n");
PyDoc_STRVAR(brotli_Compressor_finish_doc,
"Process all pending input and complete all compression, returning a string\n"
"containing the remaining compressed data. This data should be concatenated\n"
"to the output produced by any preceding calls to the 'process()' or\n"
"'flush()' methods.\n"
"After calling 'finish()', the 'process()' and 'flush()' methods\n"
"cannot be called again, and a new \"Compressor\" object should be created.\n"
"\n"
"Signature:\n"
"  finish()\n"
"\n"
"Returns:\n"
"  The compressed output data (bytes)\n"
"\n"
"Raises:\n"
"  brotli.error: If compression fails\n");
PyDoc_STRVAR(brotli_Decompressor_doc,
"An object to decompress a byte string.\n"
"\n"
"Signature:\n"
"  Decompressor()\n"
"\n"
"Raises:\n"
"  brotli.error: If arguments are invalid.\n");
PyDoc_STRVAR(brotli_Decompressor_process_doc,
"Process 'string' for decompression, returning a string that contains \n"
"decompressed output data. This data should be concatenated to the output\n"
"produced by any preceding calls to the 'process()' method.\n"
"Some or all of the input may be kept in internal buffers for later\n"
"processing, and the decompressed output data may be empty until enough input\n"
"has been accumulated.\n"
"If max_output_length is set, no more than max_output_length bytes will be\n"
"returned. If the limit is reached, further calls to process (potentially\n"
"with empty input) will continue to yield more data. If, after returning a"
"string of the length equal to limit, 'can_accept_more_data()' returns False,\n"
"'process()' must only be called with empty input until\n"
"'can_accept_more_data()' once again returns True.\n"
"\n"
"Signature:\n"
"  process(string, max_output_length=int)\n"
"\n"
"Args:\n"
"  string (bytes): The input data\n"
"\n"
"Returns:\n"
"  The decompressed output data (bytes)\n"
"\n"
"Raises:\n"
"  brotli.error: If decompression fails\n");
PyDoc_STRVAR(brotli_Decompressor_is_finished_doc,
"Checks if decoder instance reached the final state.\n"
"\n"
"Signature:\n"
"  is_finished()\n"
"\n"
"Returns:\n"
"  True  if the decoder is in a state where it reached the end of the input\n"
"        and produced all of the output\n"
"  False otherwise\n"
"\n"
"Raises:\n"
"  brotli.error: If decompression fails\n");
PyDoc_STRVAR(brotli_Decompressor_can_accept_more_data_doc,
"Checks if the decoder instance can accept more compressed data. If the"
"'decompress()' method on this instance of decompressor was never called with\n"
"max_length, this method will always return True.\n"
"\n"
"Signature:"
"  can_accept_more_data()\n"
"\n"
"Returns:\n"
"  True  if the decoder is ready to accept more compressed data via\n"
"        'decompress()'\n"
"  False if the decoder needs to output some data via 'decompress(b'')'\n"
"        before being provided any more compressed data\n");
PyDoc_STRVAR(brotli_decompress__doc__,
"Decompress a compressed byte string.\n"
"\n"
"Signature:\n"
"  decompress(string)\n"
"\n"
"Args:\n"
"  string (bytes): The compressed input data.\n"
"\n"
"Returns:\n"
"  The decompressed byte string.\n"
"\n"
"Raises:\n"
"  brotli.error: If decompressor fails.\n");
PyDoc_STRVAR(brotli_doc,
"Implementation module for the Brotli library.");
// clang-format on

typedef struct {
  PyObject_HEAD BrotliEncoderState* enc;
} brotli_Compressor;

typedef struct {
  PyObject_HEAD BrotliDecoderState* dec;
  uint8_t* unconsumed_data;
  size_t unconsumed_data_length;
} brotli_Decompressor;

typedef struct {
  int8_t value;
  int8_t ok; /* -1 default, 0 error, 1 success */
  const uint32_t bit_mask;
  const char* error_msg;
  PyObject* context; /* for error reporting */
} brotli_maybe_int;

typedef struct {
  PyObject* blocks_list;
  /* Number of whole allocated size. */
  Py_ssize_t allocated;
  Py_ssize_t size_limit;
} BlocksOutputBuffer;

#define KB (1024)
#define MB (1024 * 1024)
static const size_t kBufferBlockSizes[] = {
    32 * KB, 64 * KB, 256 * KB, 1 * MB,   4 * MB,  8 * MB,
    16 * MB, 16 * MB, 32 * MB,  32 * MB,  32 * MB, 32 * MB,
    64 * MB, 64 * MB, 128 * MB, 128 * MB, 256 * MB};
#define BUFFER_BLOCK_SIZE_COUNT \
  (sizeof(kBufferBlockSizes) / sizeof(kBufferBlockSizes[0]))
#undef KB
#undef MB

static void set_brotli_exception(const char* msg) {
  PyErr_SetString(BrotliError, msg);
}

/*
   Initialize the buffer, and grow the buffer.

   Return 0 on success
   Return -1 on failure
*/
static inline int BlocksOutputBuffer_InitAndGrow(BlocksOutputBuffer* buffer,
                                                 Py_ssize_t size_limit,
                                                 size_t* avail_out,
                                                 uint8_t** next_out) {
  PyObject* b;
  Py_ssize_t block_size = kBufferBlockSizes[0];

  assert(size_limit > 0);

  if (size_limit < block_size) {
    block_size = size_limit;
  }

  // Ensure .blocks_list was set to NULL, for BlocksOutputBuffer_OnError().
  assert(buffer->blocks_list == NULL);

  // The first block
  b = PyBytes_FromStringAndSize(NULL, block_size);
  if (b == NULL) {
    return -1;
  }

  // Create list
  buffer->blocks_list = PyList_New(1);
  if (buffer->blocks_list == NULL) {
    Py_DECREF(b);
    return -1;
  }
  PyList_SET_ITEM(buffer->blocks_list, 0, b);

  // Set variables
  buffer->allocated = block_size;
  buffer->size_limit = size_limit;

  *avail_out = (size_t)block_size;
  *next_out = (uint8_t*)PyBytes_AS_STRING(b);
  return 0;
}

/*
   Grow the buffer. The avail_out must be 0, please check it before calling.

   Return 0 on success
   Return -1 on failure
*/
static inline int BlocksOutputBuffer_Grow(BlocksOutputBuffer* buffer,
                                          size_t* avail_out,
                                          uint8_t** next_out) {
  PyObject* b;
  const Py_ssize_t list_len = Py_SIZE(buffer->blocks_list);
  size_t block_size_idx = BUFFER_BLOCK_SIZE_COUNT - 1;
  Py_ssize_t block_size;

  // Ensure no gaps in the data
  assert(*avail_out == 0);

  // Get block size
  if (list_len < (Py_ssize_t)block_size_idx) {
    block_size_idx = list_len;
  }
  block_size = (Py_ssize_t)kBufferBlockSizes[block_size_idx];

  if (block_size > buffer->size_limit - buffer->allocated) {
    block_size = buffer->size_limit - buffer->allocated;
  }

  if (block_size == 0) {
    // We are at the size_limit (either the provided one, in which case we
    // shouldn't have been called, or the implicit PY_SSIZE_T_MAX one, in
    // which case we wouldn't be able to concatenate the blocks at the end).
    set_brotli_exception(kOutputLimitError);
    return -1;
  }

  // Create the block
  b = PyBytes_FromStringAndSize(NULL, block_size);
  if (b == NULL) {
    PyErr_SetString(PyExc_MemoryError, kOomError);
    return -1;
  }
  if (PyList_Append(buffer->blocks_list, b) < 0) {
    Py_DECREF(b);
    return -1;
  }
  Py_DECREF(b);

  // Set variables
  buffer->allocated += block_size;

  *avail_out = (size_t)block_size;
  *next_out = (uint8_t*)PyBytes_AS_STRING(b);
  return 0;
}

/*
   Finish the buffer.

   Return a bytes object on success
   Return NULL on failure
*/
static inline PyObject* BlocksOutputBuffer_Finish(BlocksOutputBuffer* buffer,
                                                  size_t avail_out) {
  PyObject *result, *block;
  const Py_ssize_t list_len = Py_SIZE(buffer->blocks_list);

  // Fast path for single block
  if ((list_len == 1 && avail_out == 0) ||
      (list_len == 2 && Py_SIZE(PyList_GET_ITEM(buffer->blocks_list, 1)) ==
                            (Py_ssize_t)avail_out)) {
    block = PyList_GET_ITEM(buffer->blocks_list, 0);
    Py_INCREF(block);

    Py_CLEAR(buffer->blocks_list);
    return block;
  }

  // Final bytes object
  result = PyBytes_FromStringAndSize(NULL, buffer->allocated - avail_out);
  if (result == NULL) {
    PyErr_SetString(PyExc_MemoryError, kOomError);
    return NULL;
  }

  // Memory copy
  if (list_len > 0) {
    char* posi = PyBytes_AS_STRING(result);

    // Blocks except the last one
    Py_ssize_t i = 0;
    for (; i < list_len - 1; i++) {
      block = PyList_GET_ITEM(buffer->blocks_list, i);
      memcpy(posi, PyBytes_AS_STRING(block), Py_SIZE(block));
      posi += Py_SIZE(block);
    }
    // The last block
    block = PyList_GET_ITEM(buffer->blocks_list, i);
    memcpy(posi, PyBytes_AS_STRING(block), Py_SIZE(block) - avail_out);
  } else {
    assert(Py_SIZE(result) == 0);
  }

  Py_CLEAR(buffer->blocks_list);
  return result;
}

/* Clean up the buffer */
static inline void BlocksOutputBuffer_OnError(BlocksOutputBuffer* buffer) {
  Py_CLEAR(buffer->blocks_list);
}

static int int_convertor(PyObject* obj, brotli_maybe_int* rv) {
  long value = PyLong_AsLong(obj);
  if ((value == -1) && (PyErr_Occurred() != NULL)) {
    return 0;
  }
  if ((value < 0) || (value > 31)) {
    set_brotli_exception(rv->error_msg);
    return 0;
  }
  uint32_t bit = 1 << value;
  if ((rv->bit_mask & bit) == 0) {
    set_brotli_exception(rv->error_msg);
    return 0;
  }
  rv->value = (int8_t)value;
  rv->ok = 1;
  return 1;
}

static PyObject* compress_stream(BrotliEncoderState* enc,
                                 BrotliEncoderOperation op, uint8_t* input,
                                 size_t input_length) {
  BROTLI_BOOL ok;

  size_t available_in = input_length;
  const uint8_t* next_in = input;

  size_t available_out;
  uint8_t* next_out;
  BlocksOutputBuffer buffer = {.blocks_list = NULL};
  PyObject* ret = NULL;

  if (BlocksOutputBuffer_InitAndGrow(&buffer, PY_SSIZE_T_MAX, &available_out,
                                     &next_out) < 0) {
    goto error;
  }

  while (1) {
    Py_BEGIN_ALLOW_THREADS ok = BrotliEncoderCompressStream(
        enc, op, &available_in, &next_in, &available_out, &next_out, NULL);
    Py_END_ALLOW_THREADS if (!ok) { goto error; }

    if (available_in || BrotliEncoderHasMoreOutput(enc)) {
      if (available_out == 0) {
        if (BlocksOutputBuffer_Grow(&buffer, &available_out, &next_out) < 0) {
          goto error;
        }
      }
      continue;
    }

    break;
  }

  ret = BlocksOutputBuffer_Finish(&buffer, available_out);
  if (ret != NULL) {
    return ret;
  }

error:
  BlocksOutputBuffer_OnError(&buffer);
  return NULL;
}

static void brotli_Compressor_dealloc(brotli_Compressor* self) {
  if (self->enc) BrotliEncoderDestroyInstance(self->enc);
  PY_GET_TYPE(self)->tp_free((PyObject*)self);
}

static PyObject* brotli_Compressor_new(PyTypeObject* type, PyObject* args,
                                       PyObject* keywds) {
  brotli_Compressor* self;
  self = (brotli_Compressor*)type->tp_alloc(type, 0);
  if (self == NULL) return NULL;

  self->enc = BrotliEncoderCreateInstance(0, 0, 0);
  if (self->enc == NULL) {
    set_brotli_exception(kCompressCreateError);
    brotli_Compressor_dealloc(self);
    return NULL;
  }

  return (PyObject*)self;
}

static int brotli_Compressor_init(brotli_Compressor* self, PyObject* args,
                                  PyObject* keywds) {
  brotli_maybe_int mode = {-1, -1, 0x7 /* 0, 1, 2 */, kInvalidModeError,
                           (PyObject*)self};
  brotli_maybe_int quality = {-1, -1, 0xFFF /* 0..11 */, kInvalidQualityError,
                              (PyObject*)self};
  brotli_maybe_int lgwin = {-1, -1, 0x1FFFC00 /* 10..24 */, kInvalidLgwinError,
                            (PyObject*)self};
  brotli_maybe_int lgblock = {-1, -1, 0x1FF0001 /* 0, 16..24 */,
                              kInvalidLgblockError, (PyObject*)self};
  int ok;

  static const char* kwlist[] = {"mode", "quality", "lgwin", "lgblock", NULL};
  ok = PyArg_ParseTupleAndKeywords(args, keywds, "|O&O&O&O&:Compressor",
                                   (char**)kwlist, &int_convertor, &mode,
                                   &int_convertor, &quality, &int_convertor,
                                   &lgwin, &int_convertor, &lgblock);
  if (!ok) return -1;

  if (mode.ok == 1) {
    BrotliEncoderSetParameter(self->enc, BROTLI_PARAM_MODE,
                              (uint32_t)mode.value);
  }
  if (quality.ok == 1) {
    BrotliEncoderSetParameter(self->enc, BROTLI_PARAM_QUALITY,
                              (uint32_t)quality.value);
  }
  if (lgwin.ok == 1) {
    BrotliEncoderSetParameter(self->enc, BROTLI_PARAM_LGWIN,
                              (uint32_t)lgwin.value);
  }
  if (lgblock.ok == 1) {
    BrotliEncoderSetParameter(self->enc, BROTLI_PARAM_LGBLOCK,
                              (uint32_t)lgblock.value);
  }

  return 0;
}

static PyObject* brotli_Compressor_process(brotli_Compressor* self,
                                           PyObject* args) {
  PyObject* ret;
  Py_buffer input;

  if (!PyArg_ParseTuple(args, PY_BYTE_LIKE_ARG ":process", &input)) {
    return NULL;
  }

  ret = compress_stream(self->enc, BROTLI_OPERATION_PROCESS,
                        (uint8_t*)input.buf, input.len);
  if (ret == NULL && (PyErr_Occurred() == NULL)) {
    set_brotli_exception(kCompressProcessError);
  }

  PyBuffer_Release(&input);
  return ret;
}

static PyObject* brotli_Compressor_flush(brotli_Compressor* self) {
  PyObject* ret = compress_stream(self->enc, BROTLI_OPERATION_FLUSH, NULL, 0);
  if (ret == NULL && (PyErr_Occurred() == NULL)) {
    set_brotli_exception(kCompressFlushError);
  }
  return ret;
}

static PyObject* brotli_Compressor_finish(brotli_Compressor* self) {
  PyObject* ret = compress_stream(self->enc, BROTLI_OPERATION_FINISH, NULL, 0);
  if (!BrotliEncoderIsFinished(self->enc)) {
    Py_DECREF(ret);
    ret =  NULL;
  }
  if (ret == NULL && (PyErr_Occurred() == NULL)) {
    set_brotli_exception(kCompressFinishError);
  }
  return ret;
}

static void brotli_Decompressor_dealloc(brotli_Decompressor* self) {
  BrotliDecoderDestroyInstance(self->dec);
  if (self->unconsumed_data) free(self->unconsumed_data);
  PY_GET_TYPE(self)->tp_free((PyObject*)self);
}

static PyObject* brotli_Decompressor_new(PyTypeObject* type, PyObject* args,
                                         PyObject* keywds) {
  brotli_Decompressor* self;
  self = (brotli_Decompressor*)type->tp_alloc(type, 0);
  if (self == NULL) return NULL;

  self->dec = BrotliDecoderCreateInstance(0, 0, 0);
  if (self->dec == NULL) {
    set_brotli_exception(kDecompressCreateError);
    brotli_Decompressor_dealloc(self);
    return NULL;
  }

  self->unconsumed_data = NULL;
  self->unconsumed_data_length = 0;

  return (PyObject*)self;
}

static int brotli_Decompressor_init(brotli_Decompressor* self, PyObject* args,
                                    PyObject* keywds) {
  int ok;

  static const char* kwlist[] = {NULL};
  ok = PyArg_ParseTupleAndKeywords(args, keywds, "|:Decompressor",
                                   (char**)kwlist);
  if (!ok) return -1;

  return 0;
}

static PyObject* decompress_stream(brotli_Decompressor* self, uint8_t* input,
                                   size_t input_length,
                                   Py_ssize_t max_output_length) {
  BrotliDecoderResult result;

  size_t available_in = input_length;
  const uint8_t* next_in = input;

  size_t available_out;
  uint8_t* next_out;
  uint8_t* new_tail;
  BlocksOutputBuffer buffer = {.blocks_list = NULL};
  PyObject* ret;

  if (BlocksOutputBuffer_InitAndGrow(&buffer, max_output_length, &available_out,
                                     &next_out) < 0) {
    goto error;
  }

  while (1) {
    Py_BEGIN_ALLOW_THREADS result = BrotliDecoderDecompressStream(
        self->dec, &available_in, &next_in, &available_out, &next_out, NULL);
    Py_END_ALLOW_THREADS

        if (result == BROTLI_DECODER_RESULT_NEEDS_MORE_OUTPUT) {
      if (available_out == 0) {
        if (buffer.allocated == PY_SSIZE_T_MAX) {
          PyErr_SetString(PyExc_MemoryError, kOomError);
          goto error;
        }
        if (buffer.allocated == max_output_length) {
          // We've reached the output length limit.
          break;
        }
        if (BlocksOutputBuffer_Grow(&buffer, &available_out, &next_out) < 0) {
          goto error;
        }
      }
      continue;
    }

    if (result == BROTLI_DECODER_RESULT_ERROR || available_in != 0) {
      available_in = 0;
      goto error;
    }

    break;
  }

  ret = BlocksOutputBuffer_Finish(&buffer, available_out);
  if (ret != NULL) {
    goto finally;
  }

error:
  BlocksOutputBuffer_OnError(&buffer);
  ret = NULL;

finally:
  if (available_in > 0) {
    new_tail = malloc(available_in);
    if (new_tail == NULL) {
      available_in = 0;
      PyErr_SetString(PyExc_MemoryError, kOomError);
      goto error;
    }
    memcpy(new_tail, next_in, available_in);
  } else {
    new_tail = NULL;
  }
  if (self->unconsumed_data) {
    free(self->unconsumed_data);
  }
  self->unconsumed_data = new_tail;
  self->unconsumed_data_length = available_in;

  return ret;
}

static PyObject* brotli_Decompressor_process(brotli_Decompressor* self,
                                             PyObject* args, PyObject* keywds) {
  PyObject* ret;
  Py_buffer input;
  int ok;
  Py_ssize_t max_output_length = PY_SSIZE_T_MAX;
  uint8_t* data;
  size_t data_length;

  static char* kwlist[] = {"", "max_output_length", NULL};
  ok = PyArg_ParseTupleAndKeywords(args, keywds, PY_BYTE_LIKE_ARG "|n:process",
                                   kwlist, &input, &max_output_length);

  if (!ok) {
    return NULL;
  }

  if (self->unconsumed_data_length > 0) {
    if (input.len > 0) {
      set_brotli_exception(kDecompressSinkError);
      ret = NULL;
      goto finally;
    }
    data = self->unconsumed_data;
    data_length = self->unconsumed_data_length;
  } else {
    data = (uint8_t*)input.buf;
    data_length = input.len;
  }

  ret = decompress_stream(self, data, data_length, max_output_length);
  if (ret == NULL && (PyErr_Occurred() == NULL)) {
    set_brotli_exception(kDecompressProcessError);
  }

finally:
  PyBuffer_Release(&input);
  return ret;
}

static PyObject* brotli_Decompressor_is_finished(brotli_Decompressor* self) {
  if (BrotliDecoderIsFinished(self->dec)) {
    Py_RETURN_TRUE;
  } else {
    Py_RETURN_FALSE;
  }
}

static PyObject* brotli_Decompressor_can_accept_more_data(
    brotli_Decompressor* self) {
  if (self->unconsumed_data_length > 0) {
    Py_RETURN_FALSE;
  } else {
    Py_RETURN_TRUE;
  }
}

static PyObject* brotli_decompress(PyObject* self, PyObject* args,
                                   PyObject* keywds) {
  BrotliDecoderState* state;
  BrotliDecoderResult result;

  const uint8_t* next_in;
  size_t available_in;

  uint8_t* next_out;
  size_t available_out;
  BlocksOutputBuffer buffer = {.blocks_list = NULL};
  PyObject* ret;

  Py_buffer input;
  int ok;

  static const char* kwlist[] = {"string", NULL};
  ok = PyArg_ParseTupleAndKeywords(
      args, keywds, PY_BYTE_LIKE_ARG "|:decompress", (char**)kwlist, &input);

  if (!ok) {
    return NULL;
  }

  state = BrotliDecoderCreateInstance(0, 0, 0);

  next_in = (uint8_t*)input.buf;
  available_in = input.len;

  if (BlocksOutputBuffer_InitAndGrow(&buffer, PY_SSIZE_T_MAX, &available_out,
                                     &next_out) < 0) {
    goto error;
  }

  while (1) {
    Py_BEGIN_ALLOW_THREADS result = BrotliDecoderDecompressStream(
        state, &available_in, &next_in, &available_out, &next_out, 0);
    Py_END_ALLOW_THREADS

        if (result == BROTLI_DECODER_RESULT_NEEDS_MORE_OUTPUT) {
      if (available_out == 0) {
        if (BlocksOutputBuffer_Grow(&buffer, &available_out, &next_out) < 0) {
          goto error;
        }
      }
      continue;
    }

    break;
  }

  if (result != BROTLI_DECODER_RESULT_SUCCESS || available_in != 0) {
    goto error;
  }

  ret = BlocksOutputBuffer_Finish(&buffer, available_out);
  if (ret != NULL) {
    goto finally;
  }

error:
  BlocksOutputBuffer_OnError(&buffer);
  set_brotli_exception(kDecompressFailedError);
  ret = NULL;

finally:
  BrotliDecoderDestroyInstance(state);
  PyBuffer_Release(&input);
  return ret;
}

/* Module definition */

static PyMethodDef brotli_methods[] = {
    {"decompress", (PyCFunction)brotli_decompress, METH_VARARGS | METH_KEYWORDS,
     brotli_decompress__doc__},
    {NULL, NULL, 0, NULL}};

static struct PyModuleDef brotli_module = {
    PyModuleDef_HEAD_INIT,
    "_brotli",      /* m_name */
    brotli_doc,     /* m_doc */
    0,              /* m_size */
    brotli_methods, /* m_methods */
    NULL,           /* m_reload */
    NULL,           /* m_traverse */
    NULL,           /* m_clear */
    NULL            /* m_free */
};

static PyMethodDef brotli_Compressor_methods[] = {
    {"process", (PyCFunction)brotli_Compressor_process, METH_VARARGS,
     brotli_Compressor_process_doc},
    {"flush", (PyCFunction)brotli_Compressor_flush, METH_NOARGS,
     brotli_Compressor_flush_doc},
    {"finish", (PyCFunction)brotli_Compressor_finish, METH_NOARGS,
     brotli_Compressor_finish_doc},
    {NULL} /* Sentinel */
};

static PyMethodDef brotli_Decompressor_methods[] = {
    {"process", (PyCFunction)brotli_Decompressor_process,
     METH_VARARGS | METH_KEYWORDS, brotli_Decompressor_process_doc},
    {"is_finished", (PyCFunction)brotli_Decompressor_is_finished, METH_NOARGS,
     brotli_Decompressor_is_finished_doc},
    {"can_accept_more_data",
     (PyCFunction)brotli_Decompressor_can_accept_more_data, METH_NOARGS,
     brotli_Decompressor_can_accept_more_data_doc},
    {NULL} /* Sentinel */
};

#if PY_MAJOR_VERSION >= 3

static PyType_Slot brotli_Compressor_slots[] = {
    {Py_tp_dealloc, (destructor)brotli_Compressor_dealloc},
    {Py_tp_doc, (void*)brotli_Compressor_doc},
    {Py_tp_methods, brotli_Compressor_methods},
    {Py_tp_init, (initproc)brotli_Compressor_init},
    {Py_tp_new, brotli_Compressor_new},
    {0, 0},
};

static PyType_Spec brotli_Compressor_spec = {
    "brotli.Compressor", sizeof(brotli_Compressor), 0,
    Py_TPFLAGS_DEFAULT | Py_TPFLAGS_BASETYPE, brotli_Compressor_slots};

static PyType_Slot brotli_Decompressor_slots[] = {
    {Py_tp_dealloc, (destructor)brotli_Decompressor_dealloc},
    {Py_tp_doc, (void*)brotli_Decompressor_doc},
    {Py_tp_methods, brotli_Decompressor_methods},
    {Py_tp_init, (initproc)brotli_Decompressor_init},
    {Py_tp_new, brotli_Decompressor_new},
    {0, 0},
};

static PyType_Spec brotli_Decompressor_spec = {
    "brotli.Decompressor", sizeof(brotli_Decompressor), 0,
    Py_TPFLAGS_DEFAULT | Py_TPFLAGS_BASETYPE, brotli_Decompressor_slots};

#else

static PyTypeObject brotli_CompressorType = {
    PyObject_HEAD_INIT(NULL) 0,            /* ob_size */
    "brotli.Compressor",                   /* tp_name */
    sizeof(brotli_Compressor),             /* tp_basicsize */
    0,                                     /* tp_itemsize */
    (destructor)brotli_Compressor_dealloc, /* tp_dealloc */
    0,                                     /* tp_print */
    0,                                     /* tp_getattr */
    0,                                     /* tp_setattr */
    0,                                     /* tp_compare */
    0,                                     /* tp_repr */
    0,                                     /* tp_as_number */
    0,                                     /* tp_as_sequence */
    0,                                     /* tp_as_mapping */
    0,                                     /* tp_hash  */
    0,                                     /* tp_call */
    0,                                     /* tp_str */
    0,                                     /* tp_getattro */
    0,                                     /* tp_setattro */
    0,                                     /* tp_as_buffer */
    Py_TPFLAGS_DEFAULT,                    /* tp_flags */
    brotli_Compressor_doc,                 /* tp_doc */
    0,                                     /* tp_traverse */
    0,                                     /* tp_clear */
    0,                                     /* tp_richcompare */
    0,                                     /* tp_weaklistoffset */
    0,                                     /* tp_iter */
    0,                                     /* tp_iternext */
    brotli_Compressor_methods,             /* tp_methods */
    0,                                     /* tp_members */
    0,                                     /* tp_getset */
    0,                                     /* tp_base */
    0,                                     /* tp_dict */
    0,                                     /* tp_descr_get */
    0,                                     /* tp_descr_set */
    0,                                     /* tp_dictoffset */
    (initproc)brotli_Compressor_init,      /* tp_init */
    0,                                     /* tp_alloc */
    brotli_Compressor_new,                 /* tp_new */
};

static PyTypeObject brotli_DecompressorType = {
    PyObject_HEAD_INIT(NULL) 0,              /* ob_size */
    "brotli.Decompressor",                   /* tp_name */
    sizeof(brotli_Decompressor),             /* tp_basicsize */
    0,                                       /* tp_itemsize */
    (destructor)brotli_Decompressor_dealloc, /* tp_dealloc */
    0,                                       /* tp_print */
    0,                                       /* tp_getattr */
    0,                                       /* tp_setattr */
    0,                                       /* tp_compare */
    0,                                       /* tp_repr */
    0,                                       /* tp_as_number */
    0,                                       /* tp_as_sequence */
    0,                                       /* tp_as_mapping */
    0,                                       /* tp_hash  */
    0,                                       /* tp_call */
    0,                                       /* tp_str */
    0,                                       /* tp_getattro */
    0,                                       /* tp_setattro */
    0,                                       /* tp_as_buffer */
    Py_TPFLAGS_DEFAULT,                      /* tp_flags */
    brotli_Decompressor_doc,                 /* tp_doc */
    0,                                       /* tp_traverse */
    0,                                       /* tp_clear */
    0,                                       /* tp_richcompare */
    0,                                       /* tp_weaklistoffset */
    0,                                       /* tp_iter */
    0,                                       /* tp_iternext */
    brotli_Decompressor_methods,             /* tp_methods */
    0,                                       /* tp_members */
    0,                                       /* tp_getset */
    0,                                       /* tp_base */
    0,                                       /* tp_dict */
    0,                                       /* tp_descr_get */
    0,                                       /* tp_descr_set */
    0,                                       /* tp_dictoffset */
    (initproc)brotli_Decompressor_init,      /* tp_init */
    0,                                       /* tp_alloc */
    brotli_Decompressor_new,                 /* tp_new */
};

#endif

#if PY_MAJOR_VERSION >= 3
#define INIT_BROTLI PyInit__brotli
#define CREATE_BROTLI PyModule_Create(&brotli_module)
#define RETURN_BROTLI return m
#define RETURN_NULL return NULL
#else
#define INIT_BROTLI init_brotli
#define CREATE_BROTLI Py_InitModule3("_brotli", brotli_methods, brotli_doc)
#define RETURN_BROTLI return
#define RETURN_NULL return
#endif

PyMODINIT_FUNC INIT_BROTLI(void) {
  PyObject* m = CREATE_BROTLI;
  PyObject* error_type = NULL;
  PyObject* compressor_type = NULL;
  PyObject* decompressor_type = NULL;

  if (m == NULL) goto error;

  error_type = BrotliError;
  Py_INCREF(error_type);

  if (PyModule_AddObject(m, "error", error_type) < 0) goto error;
  error_type = NULL;

#if PY_MAJOR_VERSION >= 3
  compressor_type = PyType_FromSpec(&brotli_Compressor_spec);
  decompressor_type = PyType_FromSpec(&brotli_Decompressor_spec);
#else
  compressor_type = &brotli_CompressorType;
  Py_INCREF(compressor_type);
  decompressor_type = &brotli_DecompressorType;
  Py_INCREF(decompressor_type);
#endif
  if (compressor_type == NULL) goto error;
  if (PyType_Ready((PyTypeObject*)compressor_type) < 0) goto error;
  if (PyModule_AddObject(m, "Compressor", compressor_type) < 0) goto error;
  compressor_type = NULL;

  if (decompressor_type == NULL) goto error;
  if (PyType_Ready((PyTypeObject*)decompressor_type) < 0) goto error;
  if (PyModule_AddObject(m, "Decompressor", decompressor_type) < 0) goto error;
  decompressor_type = NULL;

  PyModule_AddIntConstant(m, "MODE_GENERIC", (int)BROTLI_MODE_GENERIC);
  PyModule_AddIntConstant(m, "MODE_TEXT", (int)BROTLI_MODE_TEXT);
  PyModule_AddIntConstant(m, "MODE_FONT", (int)BROTLI_MODE_FONT);

  char version[16]; /* 3 + 1 + 4 + 1 + 4 + 1 == 14 */
  uint32_t decoderVersion = BrotliDecoderVersion();
  snprintf(version, sizeof(version), "%d.%d.%d", decoderVersion >> 24,
           (decoderVersion >> 12) & 0xFFF, decoderVersion & 0xFFF);
  PyModule_AddStringConstant(m, "__version__", version);

  RETURN_BROTLI;

error:
  if (m != NULL) Py_DECREF(m);
  if (error_type != NULL) Py_DECREF(error_type);
  if (compressor_type != NULL) Py_DECREF(compressor_type);
  if (decompressor_type != NULL) Py_DECREF(decompressor_type);
  RETURN_NULL;
}
