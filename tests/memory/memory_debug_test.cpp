//
// edera - tests for edera/memory/memory_debug.h
//

#include <gtest/gtest.h>

#include <fstream>
#include <memory>
#include <sstream>
#include <string>

#include "edera/memory/memory_debug.h"

using edera::mem_linear_debug;
using edera::mem_queue_debug;



namespace {
    std::string read_file(const std::string &_path)
    {
        std::ifstream in(_path);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }

    mem_queue_debug make_queue_debug()
    {
        mem_queue_debug db;
        db.address_start   = 1000;
        db.address_front   = 1008;
        db.address_current = 1016;
        db.address_end     = 1032;
        db.memory_used     = 8;
        db.memory_free     = 16;
        return db;
    }
}



//=======================
//----LOG TO FILE
//=======================
TEST(mem_linear_debug, log_to_file)
{
    mem_linear_debug db;
    db.address_start   = 1000;
    db.address_current = 1010;
    db.address_end     = 1032;
    db.memory_used     = 10;
    db.memory_free     = 22;

    const std::string path = testing::TempDir() + "edera_linear_debug.log";
    db.log(path.c_str());

    const std::string text = read_file(path);
    EXPECT_NE(text.find("start:   1000"), std::string::npos);
    EXPECT_NE(text.find("current: 1010"), std::string::npos);
    EXPECT_NE(text.find("end:     1032"), std::string::npos);
    EXPECT_NE(text.find("bytes used: 10"), std::string::npos);
    EXPECT_NE(text.find("bytes free: 22"), std::string::npos);
}

TEST(mem_queue_debug, log_to_file_includes_front)
{
    mem_queue_debug db = make_queue_debug();

    const std::string path = testing::TempDir() + "edera_queue_debug.log";
    db.log(path.c_str());

    const std::string text = read_file(path);
    EXPECT_NE(text.find("front:   1008"), std::string::npos);
    EXPECT_NE(text.find("bytes free: 16"), std::string::npos);
}

TEST(mem_linear_debug, log_to_unopenable_file_does_not_crash)
{
    mem_linear_debug db;
    testing::internal::CaptureStderr();
    db.log("/nonexistent_edera_dir/x.log");
    const std::string err = testing::internal::GetCapturedStderr();
    EXPECT_NE(err.find("cannot open log file"), std::string::npos);
}



//=======================
//----LOG TO STDOUT
//=======================
TEST(mem_queue_debug, log_to_stdout)
{
    mem_queue_debug db = make_queue_debug();
    testing::internal::CaptureStdout();
    db.log();
    const std::string out = testing::internal::GetCapturedStdout();
    EXPECT_NE(out.find("ALLOCATION INFO"), std::string::npos);
    EXPECT_NE(out.find("front:   1008"), std::string::npos);
}



//=======================
//----POLYMORPHISM
//=======================
TEST(mem_linear_debug, delete_through_base_pointer)
{
    std::unique_ptr<mem_linear_debug> _db(new mem_queue_debug());   //virtual destructor
    testing::internal::CaptureStdout();
    _db->log();                                                       //dispatches to mem_queue_debug
    const std::string out = testing::internal::GetCapturedStdout();
    EXPECT_NE(out.find("front:"), std::string::npos);
}
