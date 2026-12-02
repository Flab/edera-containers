//
// edera - pool allocator: one fixed buffer split in one region of slots per type
//

#ifndef EDERA_POOL_ALLOCATOR_H
#define EDERA_POOL_ALLOCATOR_H

#include <mutex>

#include "edera/memory/memory.h"
#include "edera/memory/memory_debug.h"
#include "edera/memory/type_id.h"

namespace edera{

    //=====================================================================================
    //  pool_allocator: memory only, it never builds or destroys objects
    //  - reserve() declares the types and the slots per type: one allocation, never reallocated
    //  - allocate()/deallocate() take and give back a slot of a region, in any order, O(1)
    //  THREAD SAFETY (same model as hooks_allocator and blocks_allocator: the allocator locks)
    //  - allocate(), deallocate(), deallocate_index(), slot_index(), size(), empty(),
    //    is_allocated() and memory_log() are thread-safe: many threads can take and give back
    //    slots of the same allocator (slot_index() and is_allocated() need no lock)
    //  - the slots never move: an object in a slot is used without any lock of the allocator
    //    (an object shared by threads needs its own lock)
    //  - reserve(), reset(), remove(), move and the destructor change the whole buffer:
    //    no other thread may use the allocator meanwhile
    //=====================================================================================
    class pool_allocator
    {
    public:
        //==========================
        //----REGION LAYOUT
        //==========================
        struct region_layout
        {
            type_id_t id;
            size_t    sizeof_type;
            size_t    alignof_type;
            size_t    count;
        };//[]

        template <typename T>
        EDERA_STATIC_INLINE region_layout layout(size_t count){
            return region_layout{type_id<T>(), sizeof(T), alignof(T), count};
        }//()




    public:
        //===============
        //----DEFAULT
        //===============
        pool_allocator()
                :m_ptr_data      {nullptr}
                ,m_size          {0}
                ,m_numof_regions {0}
        {}//()

        ~pool_allocator(){
            _remove();
        }//()




        //====================
        //----COPY|MOVE
        //====================
        pool_allocator(const pool_allocator &) = delete;
        pool_allocator& operator =(const pool_allocator &) = delete;

        pool_allocator(pool_allocator &&_a)noexcept
                :m_ptr_data      {_a.m_ptr_data}
                ,m_size          {_a.m_size}
                ,m_numof_regions {_a.m_numof_regions}
        {
            _a._forget();
        }//()

        pool_allocator& operator =(pool_allocator &&_a)noexcept {
            if(this != &_a){
                _remove();
                m_ptr_data      = _a.m_ptr_data;
                m_size          = _a.m_size;
                m_numof_regions = _a.m_numof_regions;
                _a._forget();
            }//-
            return *this;
        }//()




        //===========================
        //----RESERVE & REMOVE
        //===========================
        //restarts from scratch: the previous memory is released (objects are the caller's business)
        void reserve(const region_layout *_layouts, size_t numof_layouts)
        {
            EDERA_MEM_ASSERT(_layouts != nullptr && numof_layouts > 0);
            _remove();

            //----validate
            size_t max_align = alignof(region);
            for(size_t i = 0; i < numof_layouts; ++i){
                const region_layout &_l = _layouts[i];
                EDERA_MEM_ASSERT(_l.id != nullptr && _l.count > 0 && _l.sizeof_type > 0);
                EDERA_MEM_ASSERT(_l.alignof_type > 0 && (_l.alignof_type & (_l.alignof_type - 1)) == 0);
                for(size_t j = 0; j < i; ++j){
                    EDERA_MEM_ASSERT(_layouts[j].id != _l.id);   //every type declared once
                }//-
                if(_l.alignof_type > max_align){
                    max_align = _l.alignof_type;
                }//-
            }//-

            //----first pass: size of the buffer (the start is max_align aligned)
            size_t offset = mem::checked_mul(numof_layouts, sizeof(region));
            for(size_t i = 0; i < numof_layouts; ++i){
                const region_layout &_l = _layouts[i];
                offset = _align_up(offset, _l.alignof_type);
                offset = mem::checked_add(offset, mem::checked_mul(_l.count, _l.sizeof_type));              //slots
                offset = _align_up(offset, alignof(size_t));
                offset = mem::checked_add(offset, mem::checked_mul(_l.count, sizeof(size_t)));               //free slots stack
                offset = _align_up(offset, alignof(uint64_t));
                offset = mem::checked_add(offset, mem::checked_mul(_words(_l.count), sizeof(uint64_t)));     //allocated bitmap
            }//-

            //----one allocation, never reallocated
            m_ptr_data      = mem::allocate_align(offset, max_align);
            m_size          = offset;

            //----second pass: the regions table at the start of the buffer
            region *_regions = _region_table();
            offset = numof_layouts * sizeof(region);
            for(size_t i = 0; i < numof_layouts; ++i){
                const region_layout &_l = _layouts[i];
                region &_r = *::new(_regions + i) region{};
                _r.id           = _l.id;
                _r.sizeof_type  = _l.sizeof_type;
                _r.count        = _l.count;
                _set_divisor(_r, _l.sizeof_type);

                offset          = _align_up(offset, _l.alignof_type);
                _r.slots_offset = offset;
                offset         += _l.count * _l.sizeof_type;

                offset          = _align_up(offset, alignof(size_t));
                _r.free_offset  = offset;
                offset         += _l.count * sizeof(size_t);

                offset          = _align_up(offset, alignof(uint64_t));
                _r.bits_offset  = offset;
                offset         += _words(_l.count) * sizeof(uint64_t);
            }//-
            m_numof_regions = numof_layouts;

            reset();
        }//()


        //every slot free again, the layout is kept
        void reset()
        {
            region *_regions = _region_table();
            for(size_t i = 0; i < m_numof_regions; ++i){
                region &_r = _regions[i];
                size_t *_stack = _free_stack(_r);
                for(size_t k = 0; k < _r.count; ++k){
                    _stack[k] = _r.count - 1 - k;   //pops 0, 1, 2...: contiguous slots first
                }//-
                _r.numof_free = _r.count;
                std::memset(_bits(_r), 0, _words(_r.count) * sizeof(uint64_t));
            }//-
        }//()


        void remove(){
            _remove();
        }//()




        //=======================
        //----DATA ALLOCATION
        //=======================
        //index of the region of a type, numof_regions() if the type was not declared
        size_t find_region(type_id_t id)const
        {
            const region *_regions = _region_table();
            for(size_t i = 0; i < m_numof_regions; ++i){
                if(_regions[i].id == id){
                    return i;
                }//-
            }//-
            return m_numof_regions;
        }//()


        void* allocate(size_t region_index)EDERA_RETURN_NONULL
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            region &_r = _region_at(region_index);
            EDERA_MEM_ASSERT(_r.numof_free > 0);   //region full: the space is the one declared at reserve

            const size_t index = _free_stack(_r)[--_r.numof_free];
            _set_allocated(_r, index, true);
            return _slot(_r, index);
        }//()


        //index of the slot of _ptr: aborts if _ptr is not an allocated slot of the region
        //no lock: it reads the fixed layout and the allocated bit (an atomic load)
        size_t slot_index(size_t region_index, const void *_ptr)const
        {
            return _slot_index(region_index, _ptr);
        }//()


        void deallocate(size_t region_index, void *_ptr)
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            _deallocate_index(region_index, _slot_index(region_index, _ptr));
        }//()

        //gives back slot index, already validated by slot_index() (one check, not two)
        void deallocate_index(size_t region_index, size_t index)
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            _deallocate_index(region_index, index);
        }//()


    private:
        //----unlocked helpers: _deallocate_index is called with m_mutex held
        size_t _slot_index(size_t region_index, const void *_ptr)const
        {
            const region &_r = _region_at(region_index);
            EDERA_MEM_ASSERT(_ptr != nullptr);

            const uintptr_t first   = reinterpret_cast<uintptr_t>(_slot(_r, 0));
            const uintptr_t address = reinterpret_cast<uintptr_t>(_ptr);
            EDERA_MEM_ASSERT(address >= first);
            const uint64_t distance = uint64_t(address - first);

            //index = distance / sizeof_type, computed as (distance >> shift) * inverse
            //(sizeof_type = odd << shift). A pointer that is not the start of a slot gives
            //an index >= count and fails the check
            EDERA_MEM_ASSERT((distance & _r.low_mask) == 0);   //not the start of a slot
            const uint64_t index = (distance >> _r.shift) * _r.inverse;
            EDERA_MEM_ASSERT(index < _r.count);                 //outside the region, or not the start of a slot
            EDERA_MEM_ASSERT(_is_allocated(_r, index));         //slot not allocated (double deallocate)
            return index;
        }//()


        void _deallocate_index(size_t region_index, size_t index)
        {
            region &_r = _region_at(region_index);
            EDERA_MEM_ASSERT(index < _r.count && _is_allocated(_r, index));
            _set_allocated(_r, index, false);
            _free_stack(_r)[_r.numof_free++] = index;
        }//()

    public:




        //=================
        //----GET DATA
        //=================
        //no lock: the allocated bit is read with an atomic load
        EDERA_INLINE bool is_allocated(size_t region_index, size_t index)const{
            const region &_r = _region_at(region_index);
            EDERA_MEM_ASSERT(index < _r.count);
            return _is_allocated(_r, index);
        }//()

        EDERA_INLINE void* slot(size_t region_index, size_t index){
            region &_r = _region_at(region_index);
            EDERA_MEM_ASSERT(index < _r.count);
            return _slot(_r, index);
        }//()




        //===================
        //----MEMORY INFO
        //===================
        EDERA_INLINE size_t numof_regions()const{
            return m_numof_regions;
        }//()

        EDERA_INLINE size_t capacity(size_t region_index)const{
            return _region_at(region_index).count;
        }//()

        EDERA_INLINE size_t size(size_t region_index)const{
            std::lock_guard<std::mutex> lock(m_mutex);
            const region &_r = _region_at(region_index);
            return _r.count - _r.numof_free;
        }//()

        bool empty()const{
            std::lock_guard<std::mutex> lock(m_mutex);
            const region *_regions = _region_table();
            for(size_t i = 0; i < m_numof_regions; ++i){
                if(_regions[i].numof_free != _regions[i].count){
                    return false;
                }//-
            }//-
            return true;
        }//()

        EDERA_INLINE size_t allocation_size()const{
            return m_size;
        }//()




        //================
        //----DATA LOG
        //================
        void memory_log()
        {
            mem_linear_debug db = _snapshot();
            db.log();
        }//()

        void memory_log(const char *_file)
        {
            mem_linear_debug db = _snapshot();
            db.log(_file);
        }//()




    private:
        //==========================
        //----REGION
        //==========================
        //stored at the start of the buffer: offsets keep it valid after a move
        struct region
        {
            type_id_t id;
            size_t    sizeof_type;
            size_t    count;
            size_t    slots_offset;   //count * sizeof_type bytes
            size_t    free_offset;    //stack of the free slot indices
            size_t    bits_offset;    //one bit per slot: 1 = allocated
            size_t    numof_free;
            unsigned  shift;          //sizeof_type = odd << shift
            uint64_t  low_mask;       //(1 << shift) - 1
            uint64_t  inverse;        //odd * inverse == 1 modulo 2^64
        };//[]


        //precomputes the division by sizeof_type used by slot_index()
        EDERA_STATIC_INLINE void _set_divisor(region &_r, size_t sizeof_type){
            unsigned shift = 0;
            while(((sizeof_type >> shift) & 1) == 0)
                ++shift;
            const uint64_t odd = uint64_t(sizeof_type) >> shift;
            uint64_t inverse = odd;              //inverse of odd modulo 2^64 (Newton iteration)
            for(int i = 0; i < 5; ++i)
                inverse *= 2 - odd * inverse;
            _r.shift    = shift;
            _r.low_mask = (uint64_t(1) << shift) - 1;
            _r.inverse  = inverse;
        }//()


        EDERA_STATIC_CONSTEXPR size_t _align_up(size_t offset, size_t align){
            return mem::checked_add(offset, align - 1) & ~(align - 1);
        }//()

        EDERA_STATIC_CONSTEXPR size_t _words(size_t count){
            return (count + 63) / 64;
        }//()

        EDERA_INLINE region* _region_table(){
            return static_cast<region*>(m_ptr_data);
        }//()
        EDERA_INLINE const region* _region_table()const{
            return static_cast<const region*>(m_ptr_data);
        }//()

        EDERA_INLINE region& _region_at(size_t region_index){
            EDERA_MEM_ASSERT(region_index < m_numof_regions);   //type not declared at reserve
            return _region_table()[region_index];
        }//()
        EDERA_INLINE const region& _region_at(size_t region_index)const{
            EDERA_MEM_ASSERT(region_index < m_numof_regions);
            return _region_table()[region_index];
        }//()

        EDERA_INLINE size_t* _free_stack(const region &_r){
            return static_cast<size_t*>(mem::ptr_offset_forward(m_ptr_data, _r.free_offset));
        }//()

        EDERA_INLINE uint64_t* _bits(const region &_r){
            return static_cast<uint64_t*>(mem::ptr_offset_forward(m_ptr_data, _r.bits_offset));
        }//()
        EDERA_INLINE const uint64_t* _bits(const region &_r)const{
            return static_cast<const uint64_t*>(mem::ptr_offset_forward(m_ptr_data, _r.bits_offset));
        }//()

        EDERA_INLINE void* _slot(const region &_r, size_t index)const{
            return mem::ptr_offset_forward(m_ptr_data, _r.slots_offset + index * _r.sizeof_type);
        }//()

        //the bitmap is read without the lock (slot_index, is_allocated) and written under it:
        //relaxed atomic load/store
        EDERA_INLINE bool _is_allocated(const region &_r, size_t index)const{
            return (__atomic_load_n(&_bits(_r)[index / 64], __ATOMIC_RELAXED) >> (index % 64)) & uint64_t(1);
        }//()

        //called with m_mutex held: one writer at a time
        EDERA_INLINE void _set_allocated(const region &_r, size_t index, bool allocated){
            uint64_t *_word = &_bits(_r)[index / 64];
            const uint64_t mask = uint64_t(1) << (index % 64);
            const uint64_t word = __atomic_load_n(_word, __ATOMIC_RELAXED);
            __atomic_store_n(_word, allocated ? (word | mask) : (word & ~mask), __ATOMIC_RELAXED);
        }//()

        //the counters under the lock, printed after it
        mem_linear_debug _snapshot()const
        {
            mem_linear_debug db;
            std::lock_guard<std::mutex> lock(m_mutex);
            _log(db);
            return db;
        }//()

        void _log(mem_linear_debug &_db)const
        {
            size_t used = 0;
            const region *_regions = _region_table();
            for(size_t i = 0; i < m_numof_regions; ++i){
                used += (_regions[i].count - _regions[i].numof_free) * _regions[i].sizeof_type;
            }//-
            _db.address_start   = uintptr_t(m_ptr_data);
            _db.address_current = uintptr_t(m_ptr_data) + used;
            _db.address_end     = uintptr_t(m_ptr_data) + m_size;
            _db.memory_used     = used;
            _db.memory_free     = m_size - used;
        }//()

        void _remove()
        {
            if(m_ptr_data){
                mem::deallocate_align(m_ptr_data);
            }//-
            _forget();
        }//()

        void _forget()
        {
            m_ptr_data      = nullptr;
            m_size          = 0;
            m_numof_regions = 0;
        }//()


    private:
        void   *m_ptr_data;
        size_t  m_size;
        size_t  m_numof_regions;
        mutable std::mutex m_mutex;   //guards the free stacks and bitmaps, not the objects
    };//[]

}//{}

#endif //EDERA_POOL_ALLOCATOR_H
