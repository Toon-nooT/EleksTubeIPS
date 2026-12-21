#ifndef _IPS_IMAGE_UNPACKER_H
#define _IPS_IMAGE_UNPACKER_H
#include <ESP32-targz.h>

/*
 * A cache such as /ips/cache has two directories: destDir itself and destDir + "_2". A set is unpacked
 * into the one not in use, so the set before it stays there: going back to it needs no unpacking, and
 * the displays keep a whole set if an unpack fails. A file in each says which set it holds, written
 * once all of it is there.
 */
class ImageUnpacker {
public:
    // Makes newFaces the set in use in destDir, unpacking it unless one of the two directories has it.
    // Returns the set in use afterwards, oldFaces if newFaces couldn't be unpacked.
    const String& unpackImages(const String &srcDir, const String &destDir, const String &newFaces, const String &oldFaces);

    // Whether name is the set in use in destDir. Not yet after a restart, until unpackImages() finds it
    static bool inUse(const String &destDir, const String &name);

    // The directory to draw destDir's set in use from
    static const String& cacheDir(const String &destDir);

    // Forgets that destDir holds name, as its .tar.gz was replaced. Its files go when the directory is next used.
    static void forget(const String &destDir, const String &name);

    // Whether name can be used for <name>.tar.gz in one of the /ips directories
    static bool isValidName(const String &name);

protected:
    int unpackImages(const String &fileName, const String &dest);

    static bool newUnpack;
    static const char* unpackName;

    static TarGzUnpacker& getUnpacker();

    static void statusProgressCallback(const char* name, size_t size, size_t total_unpacked);
    static void unpackProgressCallback(uint8_t progress);
};

#endif
