//
// Created by Fabio Gagliardi on 11/11/18.
//

#ifndef EDERA_HOOKS_ALLOCATOR_H
#define EDERA_HOOKS_ALLOCATOR_H

#include <mutex>

#include "edera/memory/memory.h"
#include "edera/memory/memory_debug.h"

namespace edera{



    class hooks_allocator
    {
    public:


        //============
        //----NODE------------------------------------------------------------------------------------------------------NODE
        //============
        //  THREAD SAFETY: a node is owned by one container, its functions are not thread-safe
        class alignas(EDERA_CACHE_LINE_SIZE) node   //one node = one cache line (padding added by the compiler)
        {
            friend class hooks_allocator;
        public:

            struct id_t{
                uint32_t signature{0};
                size_t   index    {0};

                id_t(uint32_t signature_id, size_t index_id)
                        :signature {signature_id}
                         ,index     {index_id}
                {}//()


                id_t()=default;
                ~id_t()=default;

                id_t(const id_t &_i)=default;
                id_t& operator =(const id_t &_i)=default;
            };//[]





        public:
            //===============
            //----DEFAULT
            //===============
            EDERA_CONSTEXPR node()
                    :m_id         {}
                     ,m_ptr_data    {nullptr}
                     ,m_capacity   {0}
                     ,m_allocations {0}
                     ,m_sizeof_type {0}
            {}//()

            ~node(){
                remove();
            }//()

            //----COPY|MOVE: forbidden, the node owns its memory
            node(const node &) = delete;
            node(node      &&) = delete;
            node& operator =(const node &) = delete;
            node& operator =(node      &&) = delete;


            EDERA_INLINE void reserve(const id_t &_id, size_t numof_elements, size_t sizeof_type)
            {
                const id_t new_id = _id;   //copy first: _id may refer to m_id, which remove() resets
                reserve(numof_elements, sizeof_type);
                m_id = new_id;
            }//()

            //memory only, the id is kept: a node with its id set by hooks_allocator::allocate(signature)
            //can be looked up by other threads meanwhile (find_node reads only the id)
            EDERA_INLINE void reserve(size_t numof_elements, size_t sizeof_type)
            {
                _release_memory();         //release previous memory and reset counters
                m_ptr_data = mem::allocate_align(mem::checked_mul(numof_elements, sizeof_type), EDERA_CACHE_LINE_SIZE);
                m_capacity = numof_elements;
                m_sizeof_type = sizeof_type;
            }//()





            //===================
            //----MEMORY INFO
            //===================
            EDERA_CONSTEXPR size_t capacity()const{
                return m_capacity;
            }//()

            EDERA_CONSTEXPR size_t size()const{
                return m_allocations;
            }//()


            EDERA_CONSTEXPR void  increases_allocations(){
                m_allocations += 1;
            }//()

            EDERA_CONSTEXPR void decreases_allocations(){
                m_allocations -= 1;
            }//()

            //sets the count directly: a container that already read size() avoids a reload
            EDERA_CONSTEXPR void set_allocations(size_t numof_allocations){
                EDERA_MEM_ASSERT(numof_allocations <= m_capacity);
                m_allocations = numof_allocations;
            }//()




            EDERA_INLINE bool empty()const {
                return m_allocations == 0;
            }//()
            EDERA_INLINE bool full()const {
                return m_allocations == m_capacity;
            }//()






            //================
            //----GET DATA
            //================
            EDERA_CONSTEXPR void* data() {
                return m_ptr_data;
            }//()
            EDERA_CONSTEXPR const void* data()const {
                return m_ptr_data;
            }//()

            EDERA_INLINE void* data(size_t offset) {
                return mem::ptr_offset_forward(m_ptr_data, offset * m_sizeof_type);
            }//()
            EDERA_INLINE const void* data(size_t offset)const {
                return mem::ptr_offset_forward(m_ptr_data, offset * m_sizeof_type);
            }//()




            //================
            //----GET ID
            //================
            EDERA_CONSTEXPR  const id_t& get_id()const{
                return m_id;
            }//()






            //================
            //----TYPE SIZE
            //================
            EDERA_CONSTEXPR size_t  get_sizeof_type()const{
                return m_sizeof_type;
            }//()


            //==================
            //----CLEAR DATA
            //==================
            EDERA_CONSTEXPR void clear(){
                m_allocations = 0;
            }//()

            EDERA_INLINE void remove()
            {
                if(m_ptr_data){
                    _release_memory();
                    m_id.signature  = 0;
                    m_id.index      = 0;
                }//-
            }//()




            //=======================
            //----DATA ALLOCATION
            //=======================
            void* allocate()EDERA_RETURN_NONULL{
                EDERA_MEM_ASSERT(m_allocations < m_capacity);

                size_t offset = m_allocations * m_sizeof_type;
                void *_address = mem::ptr_offset_forward(m_ptr_data, offset);
                ++m_allocations;

                return _address;
            }//()




            EDERA_CONSTEXPR void deallocate(){
                if(m_allocations > 0){
                    --m_allocations;
                }//-
            }//()




            //=====================
            //----EXPAND MEMORY
            //=====================
            void expand(size_t numof_elements){
                EDERA_MEM_ASSERT(m_ptr_data != nullptr);   //call reserve() before expand()

                size_t new_capacity = mem::checked_add(m_capacity, numof_elements);
                void *_new_data     = mem::allocate_align(mem::checked_mul(new_capacity, m_sizeof_type), EDERA_CACHE_LINE_SIZE);
                std::memcpy(_new_data, m_ptr_data, m_capacity * m_sizeof_type);

                void *_tmp_data = m_ptr_data;
                m_ptr_data = _new_data;
                mem::deallocate_align(_tmp_data);

                m_capacity = new_capacity;
            }//()





            //========================
            //----MEMORY LOG
            //========================
            void memory_log()
            {
                mem_linear_debug db;
                db.address_start   = uintptr_t(m_ptr_data);
                db.address_current = uintptr_t(mem::ptr_offset_forward(m_ptr_data, m_allocations * m_sizeof_type));
                db.address_end     = uintptr_t(mem::ptr_offset_forward(m_ptr_data, m_capacity * m_sizeof_type));
                db.memory_used     = db.address_current - db.address_start;
                db.memory_free     = ((db.address_end  - db.address_start) - db.memory_used);
                db.log();
            }//()


            void memory_log(const char *_file)
            {
                mem_linear_debug db;
                db.address_start   = uintptr_t(m_ptr_data);
                db.address_current = uintptr_t(mem::ptr_offset_forward(m_ptr_data, m_allocations * m_sizeof_type));
                db.address_end     = uintptr_t(mem::ptr_offset_forward(m_ptr_data, m_capacity * m_sizeof_type));
                db.memory_used     = db.address_current - db.address_start;
                db.memory_free     = ((db.address_end  - db.address_start) - db.memory_used);
                db.log(_file);
            }//()





        private:
            //frees the memory and resets the counters, the id is kept
            EDERA_INLINE void _release_memory()
            {
                if(m_ptr_data){
                    mem::deallocate_align(m_ptr_data);
                    m_ptr_data       = nullptr;
                    m_capacity      = 0;
                    m_allocations   = 0;
                    m_sizeof_type    = 0;
                }//-
            }//()


        private:
            //memory-layout----------- (padded to EDERA_CACHE_LINE_SIZE by alignas)
            id_t     m_id;
            void    *m_ptr_data;
            size_t   m_capacity;
            size_t   m_allocations;
            size_t   m_sizeof_type;
        };//[]

        static_assert(sizeof(node) == EDERA_CACHE_LINE_SIZE, "hooks_allocator::node must fit exactly one cache line");




    public:

        //=================
        //----ALLOCATOR-------------------------------------------------------------------------------------------------ALLOCATOR
        //=================
        //  THREAD SAFETY
        //  - every hooks_allocator function is thread-safe: containers on different threads
        //    can allocate and look up nodes from the same allocator
        //  - a node is owned by one container: node functions are not thread-safe
        //  - find_node() reads the node ids: build a node with allocate(signature), its id is
        //    set under the lock; changing an id later (node::reserve(id, ...)) must not
        //    overlap a lookup
        //  - remove()/reserve() destroy the nodes: no other thread may use them meanwhile
        EDERA_CONSTEXPR hooks_allocator()
            :m_ptr_data    {nullptr}
            ,m_capacity   {0}
            ,m_allocations{0}
        {}//()

        ~hooks_allocator(){
            _remove();   //no other thread can use an allocator being destroyed
        }//()

        //----COPY|MOVE: forbidden, the allocator owns its memory
        hooks_allocator(const hooks_allocator &) = delete;
        hooks_allocator(hooks_allocator      &&) = delete;
        hooks_allocator& operator =(const hooks_allocator &) = delete;
        hooks_allocator& operator =(hooks_allocator      &&) = delete;




        void reserve(size_t numof_elements){
            std::lock_guard<std::mutex> lock(m_mutex);
            _remove();   //release previous nodes and memory
            m_ptr_data = reinterpret_cast<node *>(mem::allocate_align(mem::checked_mul(sizeof(node), numof_elements), EDERA_CACHE_LINE_SIZE));
            m_capacity = numof_elements;
        }//()


        void remove(){
            std::lock_guard<std::mutex> lock(m_mutex);
            _remove();
        }//()





        //===================
        //----MEMORY INFO
        //===================
        size_t capacity()const{
            std::lock_guard<std::mutex> lock(m_mutex);
            return m_capacity;
        }//()

        size_t size()const{
            std::lock_guard<std::mutex> lock(m_mutex);
            return m_allocations;
        }//()

        bool empty()const {
            std::lock_guard<std::mutex> lock(m_mutex);
            return m_allocations == 0;
        }//()
        bool full()const {
            std::lock_guard<std::mutex> lock(m_mutex);
            return m_allocations == m_capacity;
        }//()




        //================
        //----GET DATA
        //================
        node* get_node(size_t index) {
            std::lock_guard<std::mutex> lock(m_mutex);
            EDERA_MEM_ASSERT(index < m_allocations);   //only allocated nodes are built
            return (m_ptr_data + index);
        }//()


        node* find_node(uint32_t signature){
            std::lock_guard<std::mutex> lock(m_mutex);
            node *_ptr = m_ptr_data;
            for(size_t i = 0; i < m_allocations; ++i){
                if(_ptr->m_id.signature == signature)
                    return _ptr;
                _ptr++;
            }//-
            return nullptr;
        }//()






        //=======================
        //----DATA ALLOCATION
        //=======================
        node* allocate(){
            std::lock_guard<std::mutex> lock(m_mutex);
            EDERA_MEM_ASSERT(m_allocations < m_capacity);

            node *_address = ::new((m_ptr_data + m_allocations)) node{};
            ++m_allocations;

            return _address;
        }//()

        //builds a node with its id (signature + index) set under the lock: find_node()
        //on other threads sees a complete id. Then reserve its memory with node::reserve(n, sizeof)
        node* allocate(uint32_t signature){
            std::lock_guard<std::mutex> lock(m_mutex);
            EDERA_MEM_ASSERT(m_allocations < m_capacity);

            node *_address = ::new((m_ptr_data + m_allocations)) node{};
            _address->m_id = node::id_t(signature, m_allocations);
            ++m_allocations;

            return _address;
        }//()


        void deallocate(){
            std::lock_guard<std::mutex> lock(m_mutex);
            if(m_allocations > 0){
                node *_address = (m_ptr_data + (m_allocations - 1));
                _address->~node();
                --m_allocations;
            }//-
        }//()




    private:
        //----unlocked helper: called with m_mutex already held (or from the destructor)
        void _remove(){
            if(m_ptr_data){
                for(size_t i = m_allocations; i > 0; --i)   //destroy nodes from the last one
                    (m_ptr_data + (i - 1))->~node();

                m_allocations = 0;
                m_capacity = 0;
                mem::deallocate_align(m_ptr_data);
                m_ptr_data = nullptr;
            }//-
        }//()


    private:
        node  *m_ptr_data;
        size_t m_capacity;
        size_t m_allocations;
        mutable std::mutex m_mutex;   //guards the node table, not the node data
    };//[]




    struct ecs_allocator{
        edera::hooks_allocator table_allocator{};
        edera::hooks_allocator data_allocator{};
        edera::hooks_allocator list_allocator{};

        ecs_allocator()=default;
        ~ecs_allocator()=default;
    };//[]



}//{}


#endif //EDERA_HOOKS_ALLOCATOR_H
