/*
 * uriparser - RFC 3986 URI parsing library
 *
 * Copyright (C) 2007, Weijia Song <songweijia@gmail.com>
 * Copyright (C) 2007, Sebastian Pipping <sebastian@pipping.org>
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 */

#undef NDEBUG  // because we rely on assert(3) further down

#include <cassert>
#include <cerrno>
#include <cstdlib>  // malloc, realloc, free
#include <cstring>  // memcpy
#include <limits.h>
#include <gtest/gtest.h>

#include <uriparser/Uri.h>

// For defaultMemoryManager
extern "C" {
#include "../src/UriMemory.h"
}

namespace {

static void * failingMalloc(UriMemoryManager * memory, size_t size);
static void * failingCalloc(UriMemoryManager * memory, size_t nmemb, size_t size);
static void * failingRealloc(UriMemoryManager * memory, void * ptr, size_t size);
static void * failingReallocarray(
        UriMemoryManager * memory, void * ptr, size_t nmemb, size_t size);
static void countingFree(UriMemoryManager * memory, void * ptr);

class FailingMemoryManager {
private:
    UriMemoryManager memoryManager;
    unsigned int callCountAlloc;
    unsigned int callCountFree;
    unsigned int failAllocAfterTimes;
    bool zeroingCalloc;
    bool preservingRealloc;

    friend void * failingMalloc(UriMemoryManager * memory, size_t size);
    friend void * failingCalloc(UriMemoryManager * memory, size_t nmemb, size_t size);
    friend void * failingRealloc(UriMemoryManager * memory, void * ptr, size_t size);
    friend void * failingReallocarray(
            UriMemoryManager * memory, void * ptr, size_t nmemb, size_t size);
    friend void countingFree(UriMemoryManager * memory, void * ptr);

public:
    FailingMemoryManager(unsigned int failAllocAfterTimes = 0, bool zeroingCalloc = true,
            bool preservingRealloc = true)
        : callCountAlloc(0), callCountFree(0), failAllocAfterTimes(failAllocAfterTimes) {
        this->memoryManager.malloc = failingMalloc;
        this->memoryManager.calloc = failingCalloc;
        this->memoryManager.realloc = failingRealloc;
        this->memoryManager.reallocarray = failingReallocarray;
        this->memoryManager.free = countingFree;
        this->memoryManager.userData = this;
        this->zeroingCalloc = zeroingCalloc;
        this->preservingRealloc = preservingRealloc;
    }

    UriMemoryManager * operator&() {
        return &(this->memoryManager);
    }

    unsigned int getCallCountAlloc() const {
        return this->callCountAlloc;
    }

    unsigned int getCallCountFree() const {
        return this->callCountFree;
    }
};

static void * failingMalloc(UriMemoryManager * memory, size_t size) {
    FailingMemoryManager * const fmm =
            static_cast<FailingMemoryManager *>(memory->userData);
    fmm->callCountAlloc++;
    if (fmm->callCountAlloc > fmm->failAllocAfterTimes) {
        errno = ENOMEM;
        return NULL;
    }
    return malloc(size);
}

static void * failingCalloc(UriMemoryManager * memory, size_t nmemb, size_t size) {
    FailingMemoryManager * const fmm =
            static_cast<FailingMemoryManager *>(memory->userData);
    fmm->callCountAlloc++;
    if (fmm->callCountAlloc > fmm->failAllocAfterTimes) {
        errno = ENOMEM;
        return NULL;
    }
    void * const ptr = calloc(nmemb, size);
    if (!fmm->zeroingCalloc) {
        memset(ptr, 'X', nmemb * size);
    }
    return ptr;
}

static void * failingRealloc(UriMemoryManager * memory, void * ptr, size_t size) {
    FailingMemoryManager * const fmm =
            static_cast<FailingMemoryManager *>(memory->userData);

    if (size > 0 || ptr == NULL) {
        fmm->callCountAlloc++;
        if (fmm->callCountAlloc > fmm->failAllocAfterTimes) {
            errno = ENOMEM;
            return NULL;
        }

        // The idea is to reserve the same size but to not carry over the original data
        if (ptr != NULL && !fmm->preservingRealloc) {
            free(ptr);
            ptr = malloc(size);
            if (ptr != NULL)
                memset(ptr, 'X', size);
            return ptr;
        }
    } else
        fmm->callCountFree++;

    return realloc(ptr, size);
}

static void * failingReallocarray(
        UriMemoryManager * memory, void * ptr, size_t nmemb, size_t size) {
    return uriEmulateReallocarray(memory, ptr, nmemb, size);
}

static void countingFree(UriMemoryManager * memory, void * ptr) {
    FailingMemoryManager * const fmm =
            static_cast<FailingMemoryManager *>(memory->userData);
    fmm->callCountFree++;
    return free(ptr);
}

static UriUriA parse(const char * sourceUriString) {
    UriParserStateA state;
    UriUriA uri;
    state.uri = &uri;
    assert(uriParseUriA(&state, sourceUriString) == URI_SUCCESS);
    return uri;
}

static UriQueryListA * parseQueryList(const char * queryString) {
    UriQueryListA * queryList;
    const char * const first = queryString;
    const char * const afterLast = first + strlen(first);
    assert(uriDissectQueryMallocA(&queryList, NULL, first, afterLast) == URI_SUCCESS);
    return queryList;
}

}  // namespace

TEST(MemoryManagerCompletenessSuite, AllFunctionMembersRequired) {
    UriUriA uri = parse("whatever");
    UriMemoryManager memory;

    memcpy(&memory, &defaultMemoryManager, sizeof(UriMemoryManager));
    memory.malloc = NULL;
    ASSERT_EQ(uriFreeUriMembersMmA(&uri, &memory), URI_ERROR_MEMORY_MANAGER_INCOMPLETE);

    memcpy(&memory, &defaultMemoryManager, sizeof(UriMemoryManager));
    memory.calloc = NULL;
    ASSERT_EQ(uriFreeUriMembersMmA(&uri, &memory), URI_ERROR_MEMORY_MANAGER_INCOMPLETE);

    memcpy(&memory, &defaultMemoryManager, sizeof(UriMemoryManager));
    memory.realloc = NULL;
    ASSERT_EQ(uriFreeUriMembersMmA(&uri, &memory), URI_ERROR_MEMORY_MANAGER_INCOMPLETE);

    memcpy(&memory, &defaultMemoryManager, sizeof(UriMemoryManager));
    memory.reallocarray = NULL;
    ASSERT_EQ(uriFreeUriMembersMmA(&uri, &memory), URI_ERROR_MEMORY_MANAGER_INCOMPLETE);

    memcpy(&memory, &defaultMemoryManager, sizeof(UriMemoryManager));
    memory.free = NULL;
    ASSERT_EQ(uriFreeUriMembersMmA(&uri, &memory), URI_ERROR_MEMORY_MANAGER_INCOMPLETE);

    memcpy(&memory, &defaultMemoryManager, sizeof(UriMemoryManager));
    ASSERT_EQ(uriFreeUriMembersMmA(&uri, &memory), URI_SUCCESS);
}

TEST(MemoryManagerCompletionSuite, MallocAndFreeRequired) {
    UriMemoryManager memory;
    UriMemoryManager backend;

    memcpy(&backend, &defaultMemoryManager, sizeof(UriMemoryManager));
    backend.malloc = NULL;
    ASSERT_EQ(uriCompleteMemoryManager(&memory, &backend),
            URI_ERROR_MEMORY_MANAGER_INCOMPLETE);

    memcpy(&backend, &defaultMemoryManager, sizeof(UriMemoryManager));
    backend.free = NULL;
    ASSERT_EQ(uriCompleteMemoryManager(&memory, &backend),
            URI_ERROR_MEMORY_MANAGER_INCOMPLETE);
}

TEST(MemoryManagerTestingSuite, DefaultMemoryManager) {
    ASSERT_EQ(uriTestMemoryManagerEx(&defaultMemoryManager, URI_TRUE), URI_SUCCESS);
}

TEST(MemoryManagerTestingSuite, ReallocFailureDoesNotLeak) {
    FailingMemoryManager failingMemoryManager(/*failAllocAfterTimes=*/3);

    ASSERT_EQ(uriTestMemoryManagerEx(&failingMemoryManager, URI_FALSE),
            URI_ERROR_MEMORY_MANAGER_FAULTY);
    EXPECT_EQ(failingMemoryManager.getCallCountAlloc(), 4U);
    EXPECT_EQ(failingMemoryManager.getCallCountFree(), 3U);
}

TEST(MemoryManagerTestingSuite, AllFailuresHandled) {  // relies on AddressSanitizer
    unsigned prevCountAlloc = 0;
    for (unsigned failAllocAfterTimes = 0; failAllocAfterTimes < UINT_MAX;
            failAllocAfterTimes++) {
        FailingMemoryManager failingMemoryManager(failAllocAfterTimes);
        const int error = uriTestMemoryManagerEx(&failingMemoryManager, URI_TRUE);

        EXPECT_LE(failingMemoryManager.getCallCountFree(),
                failingMemoryManager.getCallCountAlloc());

        if (error == URI_SUCCESS) {
            if (failingMemoryManager.getCallCountAlloc() == prevCountAlloc)
                break;

            prevCountAlloc = failingMemoryManager.getCallCountAlloc();
        }
    }
}

TEST(MemoryManagerTestingSuite, BadCallocAndReallocDetected) {
    struct TestCase {
        bool preservingRealloc;
        bool zeroingCalloc;
        int expectedError;
    };

    TestCase cases[] = {
            {
                    true,
                    true,
                    URI_SUCCESS,
            },
            {
                    false,
                    true,
                    URI_ERROR_MEMORY_MANAGER_FAULTY,
            },
            {
                    true,
                    false,
                    URI_ERROR_MEMORY_MANAGER_FAULTY,
            },
            {
                    false,
                    false,
                    URI_ERROR_MEMORY_MANAGER_FAULTY,
            },
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(TestCase); i++) {
        const bool zeroingCalloc = cases[i].zeroingCalloc;
        const bool preservingRealloc = cases[i].preservingRealloc;
        const int expectedError = cases[i].expectedError;

        FailingMemoryManager failingMemoryManager(20, zeroingCalloc, preservingRealloc);
        EXPECT_EQ(
                uriTestMemoryManagerEx(&failingMemoryManager, URI_FALSE), expectedError);
    }
}

TEST(MemoryManagerCompletionSuite, MallocAndFreeSufficient) {
    UriMemoryManager memory;
    UriMemoryManager backend;

    memset(&backend, 0, sizeof(UriMemoryManager));
    backend.malloc = defaultMemoryManager.malloc;
    backend.free = defaultMemoryManager.free;

    ASSERT_EQ(uriCompleteMemoryManager(&memory, &backend), URI_SUCCESS);

    ASSERT_EQ(uriTestMemoryManagerEx(&memory, URI_TRUE), URI_SUCCESS);
}

TEST(MemoryManagerTestingSuite, EmulateCalloc) {
    UriMemoryManager partialEmulationMemoryManager;
    memcpy(&partialEmulationMemoryManager, &defaultMemoryManager,
            sizeof(UriMemoryManager));
    partialEmulationMemoryManager.calloc = uriEmulateCalloc;

    ASSERT_EQ(uriTestMemoryManagerEx(&partialEmulationMemoryManager, URI_TRUE),
            URI_SUCCESS);
}

TEST(MemoryManagerTestingSuite, EmulateReallocarray) {
    UriMemoryManager partialEmulationMemoryManager;
    memcpy(&partialEmulationMemoryManager, &defaultMemoryManager,
            sizeof(UriMemoryManager));
    partialEmulationMemoryManager.reallocarray = uriEmulateReallocarray;

    ASSERT_EQ(uriTestMemoryManagerEx(&partialEmulationMemoryManager, URI_TRUE),
            URI_SUCCESS);
}

TEST(MemoryManagerTestingOverflowDetectionSuite, EmulateCalloc) {
    EXPECT_GT(2 * sizeof(size_t), sizeof(void *));

    errno = 0;
    ASSERT_EQ(NULL, uriEmulateCalloc(&defaultMemoryManager, (size_t)-1, (size_t)-1));
    ASSERT_EQ(errno, ENOMEM);
}

TEST(MemoryManagerTestingOverflowDetectionSuite, EmulateReallocarray) {
    EXPECT_GT(2 * sizeof(size_t), sizeof(void *));

    errno = 0;
    ASSERT_EQ(NULL,
            uriEmulateReallocarray(&defaultMemoryManager, NULL, (size_t)-1, (size_t)-1));
    ASSERT_EQ(errno, ENOMEM);
}

TEST(MemoryManagerTestingSuite, EmulateCallocAndReallocarray) {
    UriMemoryManager partialEmulationMemoryManager;
    memcpy(&partialEmulationMemoryManager, &defaultMemoryManager,
            sizeof(UriMemoryManager));
    partialEmulationMemoryManager.calloc = uriEmulateCalloc;
    partialEmulationMemoryManager.reallocarray = uriEmulateReallocarray;

    ASSERT_EQ(uriTestMemoryManagerEx(&partialEmulationMemoryManager, URI_TRUE),
            URI_SUCCESS);
}

TEST(FailingMemoryManagerSuite, AddBaseUriExMm) {
    UriUriA absoluteDest;
    UriUriA relativeSource = parse("foo");
    UriUriA absoluteBase = parse("http://example.org/bar");
    const UriResolutionOptions options = URI_RESOLVE_STRICTLY;
    FailingMemoryManager failingMemoryManager;

    ASSERT_EQ(uriAddBaseUriExMmA(&absoluteDest, &relativeSource, &absoluteBase, options,
                      &failingMemoryManager),
            URI_ERROR_MALLOC);

    uriFreeUriMembersA(&relativeSource);
    uriFreeUriMembersA(&absoluteBase);
}

TEST(FailingMemoryManagerSuite, ComposeQueryMallocExMm) {
    char * dest = NULL;
    UriQueryListA * const queryList = parseQueryList("k1=v1");
    UriBool spaceToPlus = URI_TRUE;  // not of interest
    UriBool normalizeBreaks = URI_TRUE;  // not of interest
    FailingMemoryManager failingMemoryManager;

    ASSERT_EQ(uriComposeQueryMallocExMmA(&dest, queryList, spaceToPlus, normalizeBreaks,
                      &failingMemoryManager),
            URI_ERROR_MALLOC);

    uriFreeQueryListA(queryList);
}

TEST(FailingMemoryManagerSuite, DissectQueryMallocExMm) {
    UriQueryListA * queryList;
    int itemCount;
    const char * const first = "k1=v1&k2=v2";
    const char * const afterLast = first + strlen(first);
    const UriBool plusToSpace = URI_TRUE;  // not of interest
    const UriBreakConversion breakConversion = URI_BR_DONT_TOUCH;  // not o. i.
    FailingMemoryManager failingMemoryManager;

    ASSERT_EQ(uriDissectQueryMallocExMmA(&queryList, &itemCount, first, afterLast,
                      plusToSpace, breakConversion, &failingMemoryManager),
            URI_ERROR_MALLOC);
}

TEST(FailingMemoryManagerSuite, FreeQueryListMm) {
    UriQueryListA * const queryList = parseQueryList("k1=v1");
    FailingMemoryManager failingMemoryManager;
    ASSERT_EQ(failingMemoryManager.getCallCountFree(), 0U);

    uriFreeQueryListMmA(queryList, &failingMemoryManager);

    ASSERT_GE(failingMemoryManager.getCallCountFree(), 1U);
}

TEST(FailingMemoryManagerSuite, FreeUriMembersMm) {
    UriUriA uri = parse("http://example.org/");
    FailingMemoryManager failingMemoryManager;
    ASSERT_EQ(failingMemoryManager.getCallCountFree(), 0U);

    uriFreeUriMembersMmA(&uri, &failingMemoryManager);

    ASSERT_GE(failingMemoryManager.getCallCountFree(), 1U);
    uriFreeUriMembersA(&uri);
}

TEST(FailingMemoryManagerSuite, IsWellFormedHostIp6Mm) {
    FailingMemoryManager failingMemoryManager;
    const char * const first = "::1";
    const char * const afterLast = first + strlen(first);
    EXPECT_EQ(failingMemoryManager.getCallCountAlloc(), 0U);

    EXPECT_EQ(uriIsWellFormedHostIp6MmA(first, afterLast, &failingMemoryManager),
            URI_ERROR_MALLOC);

    EXPECT_EQ(failingMemoryManager.getCallCountAlloc(), 1U);
}

TEST(FailingMemoryManagerSuite, IsWellFormedHostIpFutureMm) {
    FailingMemoryManager failingMemoryManager;
    const char * const first = "v7.host";
    const char * const afterLast = first + strlen(first);
    EXPECT_EQ(failingMemoryManager.getCallCountAlloc(), 0U);

    EXPECT_EQ(uriIsWellFormedHostIpFutureMmA(first, afterLast, &failingMemoryManager),
            URI_ERROR_MALLOC);

    EXPECT_EQ(failingMemoryManager.getCallCountAlloc(), 1U);
}

TEST(FailingMemoryManagerSuite, SetPortTextMm) {
    UriUriA uri = parse("https://host/");
    FailingMemoryManager failingMemoryManager;
    const char * const first = "443";
    const char * const afterLast = first + strlen(first);
    ASSERT_EQ(failingMemoryManager.getCallCountAlloc(), 0U);

    ASSERT_EQ(uriSetPortTextMmA(&uri, first, afterLast, &failingMemoryManager),
            URI_ERROR_MALLOC);

    ASSERT_EQ(failingMemoryManager.getCallCountAlloc(), 1U);

    uriFreeUriMembersA(&uri);
}

TEST(FailingMemoryManagerSuite, SetQueryMm) {
    UriUriA uri = parse("scheme://host/");
    FailingMemoryManager failingMemoryManager;
    const char * const first = "k1=v1";
    const char * const afterLast = first + strlen(first);
    ASSERT_EQ(failingMemoryManager.getCallCountAlloc(), 0U);

    ASSERT_EQ(uriSetQueryMmA(&uri, first, afterLast, &failingMemoryManager),
            URI_ERROR_MALLOC);

    ASSERT_EQ(failingMemoryManager.getCallCountAlloc(), 1U);

    uriFreeUriMembersA(&uri);
}

TEST(FailingMemoryManagerSuite, SetUserInfoMm) {
    UriUriA uri = parse("scheme://host/");
    FailingMemoryManager failingMemoryManager;
    const char * const first = "user:password";
    const char * const afterLast = first + strlen(first);
    ASSERT_EQ(failingMemoryManager.getCallCountAlloc(), 0U);

    ASSERT_EQ(uriSetUserInfoMmA(&uri, first, afterLast, &failingMemoryManager),
            URI_ERROR_MALLOC);

    ASSERT_EQ(failingMemoryManager.getCallCountAlloc(), 1U);

    uriFreeUriMembersA(&uri);
}

namespace {
void testNormalizeSyntaxWithFailingMallocCallsFreeTimes(const char * uriString,
        unsigned int mask, unsigned int failAllocAfterTimes = 0,
        unsigned int expectedCallCountFree = 0) {
    UriUriA uri = parse(uriString);
    FailingMemoryManager failingMemoryManager(failAllocAfterTimes);

    ASSERT_EQ(
            uriNormalizeSyntaxExMmA(&uri, mask, &failingMemoryManager), URI_ERROR_MALLOC);

    EXPECT_EQ(failingMemoryManager.getCallCountFree(), expectedCallCountFree);

    uriFreeUriMembersA(&uri);
}
}  // namespace

TEST(FailingMemoryManagerSuite, NormalizeSyntaxExMmScheme) {
    testNormalizeSyntaxWithFailingMallocCallsFreeTimes(
            "hTTp://example.org/path", URI_NORMALIZE_SCHEME);
}

TEST(FailingMemoryManagerSuite, NormalizeSyntaxExMmEmptyUserInfo) {
    testNormalizeSyntaxWithFailingMallocCallsFreeTimes(
            "//@:123", URI_NORMALIZE_USER_INFO);
}

TEST(FailingMemoryManagerSuite, NormalizeSyntaxExMmEmptyHostRegname) {
    testNormalizeSyntaxWithFailingMallocCallsFreeTimes("//:123", URI_NORMALIZE_HOST);
}

TEST(FailingMemoryManagerSuite, NormalizeSyntaxExMmEmptyQuery) {
    testNormalizeSyntaxWithFailingMallocCallsFreeTimes("//:123?", URI_NORMALIZE_QUERY);
}

TEST(FailingMemoryManagerSuite, NormalizeSyntaxExMmEmptyFragment) {
    testNormalizeSyntaxWithFailingMallocCallsFreeTimes("//:123#", URI_NORMALIZE_FRAGMENT);
}

TEST(FailingMemoryManagerSuite, NormalizeSyntaxExMmHostTextIp4) {  // issue #121
    testNormalizeSyntaxWithFailingMallocCallsFreeTimes(
            "//192.0.2.0:123" /* RFC 5737 */, URI_NORMALIZE_HOST, 1, 1);
}

TEST(FailingMemoryManagerSuite, NormalizeSyntaxExMmHostTextIp6) {  // issue #121
    testNormalizeSyntaxWithFailingMallocCallsFreeTimes(
            "//[2001:db8::]:123" /* RFC 3849 */, URI_NORMALIZE_HOST, 1, 1);
}

TEST(FailingMemoryManagerSuite, NormalizeSyntaxExMmHostTextRegname) {  // issue #121
    testNormalizeSyntaxWithFailingMallocCallsFreeTimes(
            "//host123.test:123" /* RFC 6761 */, URI_NORMALIZE_HOST, 1, 1);
}

TEST(FailingMemoryManagerSuite, NormalizeSyntaxExMmHostTextFuture) {  // issue #121
    testNormalizeSyntaxWithFailingMallocCallsFreeTimes(
            "//[v7.X]:123" /* arbitrary IPvFuture */, URI_NORMALIZE_HOST, 1, 1);
}

TEST(FailingMemoryManagerSuite, ParseSingleUriExMm) {
    UriUriA uri;
    const char * const first = "k1=v1&k2=v2";
    const char * const afterLast = first + strlen(first);
    FailingMemoryManager failingMemoryManager;

    ASSERT_EQ(uriParseSingleUriExMmA(&uri, first, afterLast, NULL, &failingMemoryManager),
            URI_ERROR_MALLOC);
}

TEST(FailingMemoryManagerSuite, RemoveBaseUriMm) {
    UriUriA dest;
    UriUriA absoluteSource = parse("http://example.org/a/b/c/");
    UriUriA absoluteBase = parse("http://example.org/a/");
    const UriBool domainRootMode = URI_TRUE;  // not of interest
    FailingMemoryManager failingMemoryManager;

    ASSERT_EQ(uriRemoveBaseUriMmA(&dest, &absoluteSource, &absoluteBase, domainRootMode,
                      &failingMemoryManager),
            URI_ERROR_MALLOC);

    uriFreeUriMembersA(&absoluteSource);
    uriFreeUriMembersA(&absoluteBase);
}

namespace {

static void * mallocOnlyMalloc(UriMemoryManager * memory, size_t size) {
    (void)memory;
    return malloc(size);
}

static void * mallocOnlyCalloc(UriMemoryManager * memory, size_t nmemb, size_t size) {
    (void)memory;
    (void)nmemb;
    (void)size;
    errno = ENOMEM;
    return NULL;
}

static void * mallocOnlyRealloc(UriMemoryManager * memory, void * ptr, size_t size) {
    (void)memory;
    return realloc(ptr, size);
}

static void * mallocOnlyReallocarray(
        UriMemoryManager * memory, void * ptr, size_t nmemb, size_t size) {
    (void)memory;
    return uriEmulateReallocarray(&defaultMemoryManager, ptr, nmemb, size);
}

static void mallocOnlyFree(UriMemoryManager * memory, void * ptr) {
    (void)memory;
    free(ptr);
}

}  // namespace

TEST(FailingMemoryManagerSuite, NormalizeSyntaxPathKeepsTailAfterCallocFailure) {
    UriUriA uri = parse("http://example.org/a/b/c/..");
    UriMemoryManager memory;
    UriPathSegmentA * walker;
    int segmentCount = 0;

    ASSERT_EQ(uriMakeOwnerA(&uri), URI_SUCCESS);

    memory.malloc = mallocOnlyMalloc;
    memory.calloc = mallocOnlyCalloc;
    memory.realloc = mallocOnlyRealloc;
    memory.reallocarray = mallocOnlyReallocarray;
    memory.free = mallocOnlyFree;
    memory.userData = NULL;

    ASSERT_EQ(
            uriNormalizeSyntaxExMmA(&uri, URI_NORMALIZE_PATH, &memory), URI_ERROR_MALLOC);

    ASSERT_NE(uri.pathHead, (UriPathSegmentA *)NULL);
    ASSERT_NE(uri.pathTail, (UriPathSegmentA *)NULL);

    walker = uri.pathHead;
    while (walker != NULL) {
        segmentCount++;
        if (walker->next == NULL) {
            EXPECT_EQ(walker, uri.pathTail);
        }
        walker = walker->next;
    }
    EXPECT_EQ(segmentCount, 4);
    EXPECT_EQ(uri.pathTail->next, (UriPathSegmentA *)NULL);

    uriFreeUriMembersA(&uri);
}
